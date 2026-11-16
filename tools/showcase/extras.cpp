// The showcase games' extras (build-core, 2026-11-16 night): what the autopilot does not build, added to a finished
// showcase save by script with the building tools (docs/core/api.md 25):
//   1. a double-track trunk between two of the biggest cities: the autopilot's line between them, its stretches on the
//      ground doubled by passing loops (points at both ends, exit signals for left-hand running), expresses and mail
//      trains on it in both directions;
//   2. sea quays by two coastal towns, with a ferry, a coaster, a tanker and (from its year) a container ship;
//   3. from 2030: a maglev line into the biggest city.
// Then ten minutes of play and the checks: nothing stuck, no crash, money rising. Run on the build PC (tools/showcase/extras.sh).
//   extras <in.wbsave> <year> <out.wbsave> <out.log>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "wb/mapfile.h"
#include "wb/text.h"
#include "wb/world.h"

#define main autopilot_main
#include "../../core/tools/autopilot.cpp"
#undef main

namespace {
std::FILE* g_log = nullptr;
void say(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    std::vfprintf(g_log != nullptr ? g_log : stdout, fmt, a);
    va_end(a);
    std::fflush(g_log != nullptr ? g_log : stdout);
}
i32 cheb(const Town& a, const Town& b) { return std::max(std::abs(a.cx - b.cx), std::abs(a.cy - b.cy)); }
std::string where(const World& w, u32 station) {
    const Station* st = w.stations.get(station);
    if (st == nullptr || st->tiles.empty()) return "?";
    const u32 t = st->tiles[st->tiles.size() / 2];
    return st->name + " at map " + std::to_string(w.map.tile_x(t) * 8 + 4) + "," + std::to_string(w.map.tile_y(t) * 8 + 4) + " m";
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: extras <in.wbsave> <year> <out.wbsave> <out.log>\n");
        return 2;
    }
    const i32 year = std::atoi(argv[2]);
    const bool no_double = argc > 5 && std::strcmp(argv[5], "--no-double") == 0;
    const bool port_only = argc > 5 && std::strcmp(argv[5], "--port-only") == 0; // (a save that has the trunk and maglev already)
    g_log = std::fopen(argv[4], "w");
    std::string err, bytes;
    Pilot p;
    p.content = load_content_dir("content", &err);
    if (p.content == nullptr || !read_file(argv[1], bytes) || !p.w.load_snapshot(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), p.content, &err)) {
        say("cannot load %s: %s\n", argv[1], err.c_str());
        return 1;
    }
    bytes.clear();
    bytes.shrink_to_fit();
    World& w = p.w;
    const Content& c = *p.content;
    g_quiet = true;
    g_print = false;
    g_until = year + 1; // the era's engines and coaches
    const i64 money_before = w.companies[0].money;
    const bool unlimited_before = w.companies[0].unlimited;
    w.companies[0].unlimited = true; // building the extras is not the point
    p.max_trains = 6;
    say("%s: year %d, %u trains, %u ships, money %lld\n", argv[1], w.cal.year, w.trains.live_count(), w.ships.live_count(), static_cast<long long>(money_before));

    std::vector<u32> towns; // slots, biggest first
    for (u32 i = 0; i < w.towns.slot_count(); ++i)
        if (w.towns.alive_at(i)) towns.push_back(i);
    std::sort(towns.begin(), towns.end(), [&](u32 a, u32 b) { return w.towns.at(a).population != w.towns.at(b).population ? w.towns.at(a).population > w.towns.at(b).population : a < b; });

    // ---- Rail lines between towns, with stations of their own ---------------------------------------------------
    // A town's station: a straight run of `len` platform tiles within 36 tiles of its centre that plans as it is,
    // with open ground straight on from both ends (the towns keep a station strip by their centre), nearest first.
    struct Site2 {
        bool ok = false;
        i32 x = 0, y = 0;
        Axis axis = kAxisEW;
        i32 len = 0;
    };
    const auto free_tile = [&](i32 x, i32 y) {
        if (!w.map.has_tile(x, y)) return false;
        const Tile& t = w.map.tile(x, y);
        return t.track == 0 && t.road == 0 && t.station == 0 && t.depot == 0 && (t.flags & kTileBlocked) == 0 && t.ground != static_cast<u8>(Ground::Water);
    };
    // Searched round a point at the town's edge on the side facing `toward` (a station deep in a city cannot be
    // reached through it), within 40 tiles of that point.
    const auto find_site2 = [&](const Town& t0, i32 len, const Town& toward) {
        Town t = t0;
        {
            const double rad = 4.0 + 1.5 * std::sqrt(static_cast<double>(t0.houses.size()));
            const double dx0 = toward.cx - t0.cx, dy0 = toward.cy - t0.cy;
            const double dl = std::max(1.0, std::sqrt(dx0 * dx0 + dy0 * dy0));
            t.cx = t0.cx + static_cast<i32>(dx0 / dl * rad * 0.8);
            t.cy = t0.cy + static_cast<i32>(dy0 / dl * rad * 0.8);
        }
        Site2 best;
        i64 best_d = -1;
        for (i32 r = 0; r <= 40; ++r)
            for (i32 dy = -r; dy <= r; ++dy)
                for (i32 dx = -r; dx <= r; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                    for (const Axis ax : {kAxisEW, kAxisNS}) {
                        const i32 sx = ax == kAxisEW ? 1 : 0, sy = ax == kAxisNS ? 1 : 0;
                        const i32 x0 = t.cx + dx - sx * (len / 2), y0 = t.cy + dy - sy * (len / 2);
                        const i64 d = static_cast<i64>(dx) * dx + static_cast<i64>(dy) * dy;
                        if (best_d >= 0 && d >= best_d) continue;
                        bool open = true; // the run and 4 tiles straight on at each end
                        for (i32 k = -3; k < len + 3 && open; ++k) open = free_tile(x0 + sx * k, y0 + sy * k);
                        if (!open) continue;
                        if (!w.plan(tool::platform(w.map, x0, y0, ax, len)).ok()) continue;
                        best = Site2{true, x0, y0, ax, len};
                        best_d = d;
                    }
                }
        return best;
    };
    struct RailLine {
        bool ok = false;
        u32 line = kNoId, mail = kNoId, depot = kNoId, st_a = kNoId, st_b = kNoId;
        std::string name;
        i32 doubled = 0;
    };
    // The end node of a site towards a point, and the tile beyond its other end.
    const auto end_toward = [&](const Site2& s2, i32 tx, i32 ty, tool::Node& node, i32& bx, i32& by, Edge& back) {
        const i32 sx = s2.axis == kAxisEW ? 1 : 0, sy = s2.axis == kAxisNS ? 1 : 0;
        const bool far_end = (s2.axis == kAxisEW ? tx > s2.x + s2.len / 2 : ty > s2.y + s2.len / 2);
        if (s2.axis == kAxisEW) node = far_end ? tool::Node{2 * (s2.x + s2.len), 2 * s2.y + 1} : tool::Node{2 * s2.x, 2 * s2.y + 1};
        else node = far_end ? tool::Node{2 * s2.x + 1, 2 * (s2.y + s2.len)} : tool::Node{2 * s2.x + 1, 2 * s2.y};
        bx = far_end ? s2.x - sx : s2.x + sx * s2.len; // the tile beyond the other end (a depot there)
        by = far_end ? s2.y - sy : s2.y + sy * s2.len;
        back = s2.axis == kAxisEW ? (far_end ? kEdgeE : kEdgeW) : (far_end ? kEdgeN : kEdgeS); // the depot's door faces the platform
    };
    const auto build_rail = [&](u32 slot_a, u32 slot_b, u8 rail, int expresses, int mails) {
        RailLine rl;
        const Town ta = w.towns.at(slot_a); // (copies: the world is replaced below)
        const Town tb = w.towns.at(slot_b);
        const i32 len = rail == kRailMaglev ? 12 : 10;
        const Site2 sa = find_site2(ta, len, tb), sb = find_site2(tb, len, ta);
        if (!sa.ok || !sb.ok) {
            say("  %s - %s: no station site (%s)\n", ta.name.c_str(), tb.name.c_str(), !sa.ok ? ta.name.c_str() : tb.name.c_str());
            return rl;
        }
        tool::Node na, nb;
        i32 dax = 0, day = 0, dbx = 0, dby = 0;
        Edge ea = kEdgeS, eb = kEdgeS;
        end_toward(sa, sb.x, sb.y, na, dax, day, ea);
        end_toward(sb, sa.x, sa.y, nb, dbx, dby, eb);
        World trial = w;
        tool::DragOptions o;
        o.rail = rail;
        o.curve_radius_m = rail == kRailMaglev ? 0 : -1;
        o.buy_buildings = true;
        // Maglev: its track first, under the platforms too (a platform keeps the kind of the track it is built on).
        if (rail == kRailMaglev)
            for (const Site2* s2 : {&sa, &sb}) {
                const tool::Node a = s2->axis == kAxisEW ? tool::Node{2 * s2->x, 2 * s2->y + 1} : tool::Node{2 * s2->x + 1, 2 * s2->y};
                const tool::Node b = s2->axis == kAxisEW ? tool::Node{2 * (s2->x + s2->len), 2 * s2->y + 1} : tool::Node{2 * s2->x + 1, 2 * (s2->y + s2->len)};
                if (!trial.execute(tool::drag_track(trial.map, c, a, b, o)).ok()) {
                    say("  %s - %s: maglev track at a station refused\n", ta.name.c_str(), tb.name.c_str());
                    return rl;
                }
            }
        const CmdResult pa = trial.execute(tool::platform(trial.map, sa.x, sa.y, sa.axis, sa.len));
        const CmdResult pb = trial.execute(tool::platform(trial.map, sb.x, sb.y, sb.axis, sb.len));
        if (!pa.ok() || !pb.ok()) {
            say("  %s - %s: platforms refused (%s)\n", ta.name.c_str(), tb.name.c_str(), err_text(pa.ok() ? pb.err : pa.err));
            return rl;
        }
        // In legs of about 90 tiles towards waypoints on the straight line between the two ends (one search over
        // the whole way gives up in a busy region); a refused leg tries its waypoint moved aside. Each leg must leave
        // the last one's end within 45 degrees (drag_join checks it; route_track's are checked by track_path).
        {
            const auto end_piece = [&](const World& ww, tool::Node n) -> PieceRef { // a piece of track at node n
                const bool horiz = (n.hy & 1) == 0; // on a tile's south or north edge
                for (int side = 0; side < 2; ++side) {
                    const i32 x = horiz ? n.hx / 2 : n.hx / 2 - side, y = horiz ? n.hy / 2 - side : n.hy / 2;
                    if (!ww.map.has_tile(x, y)) continue;
                    const u8 tr = ww.map.tile(x, y).track;
                    for (int pc = 0; pc < kPieceCount; ++pc)
                        if ((tr & (1u << pc)) != 0) {
                            const Edge e = horiz ? (side == 0 ? kEdgeS : kEdgeN) : (side == 0 ? kEdgeW : kEdgeE);
                            if (kPieceEndA[pc] == e || kPieceEndB[pc] == e) return make_ref(ww.map.tile_index(x, y), kLayerSurface, static_cast<Piece>(pc), 0);
                        }
                }
                return 0;
            };
            const PieceRef from_piece = end_piece(trial, na);
            tool::Node at = na;
            const i32 dist = std::max(std::abs(nb.hx - na.hx), std::abs(nb.hy - na.hy)) / 2;
            const i32 legs = std::max(1, (dist + 89) / 90);
            bool whole = from_piece != 0;
            for (i32 k = 1; k <= legs && whole; ++k) {
                bool leg_ok = false;
                for (const i32 aside : {0, 12, -12, 24, -24, 40, -40}) {
                    if (leg_ok) break;
                    tool::Node to = nb;
                    if (k < legs) {
                        const i32 hx = na.hx + (nb.hx - na.hx) * k / legs, hy = na.hy + (nb.hy - na.hy) * k / legs;
                        const i32 ox = (nb.hy - na.hy) != 0 ? aside : 0, oy = (nb.hy - na.hy) != 0 ? 0 : aside;
                        to = tool::Node{hx + ox, hy + oy};
                        if (((to.hx ^ to.hy) & 1) == 0) ++to.hx;
                    } else if (aside != 0) {
                        break;
                    }
                    for (int how = 0; how < 2 && !leg_ok; ++how) {
                        tool::Node reached = to;
                        bool joined = false;
                        const Command leg = how == 0 ? tool::drag_join(trial.map, c, at, to, o, &reached, &joined) : tool::route_track(trial.map, c, at, to, o, &reached);
                        const bool last = k == legs;
                        const i32 progress = std::max(std::abs(reached.hx - at.hx), std::abs(reached.hy - at.hy));
                        if (leg.ext.empty() || (last && (reached.hx != to.hx || reached.hy != to.hy)) || progress < 20 || !trial.plan(leg).ok()) continue;
                        World next = trial;
                        if (!next.execute(leg).ok()) continue;
                        const PieceRef here = end_piece(next, reached);
                        if (here == 0 || tool::track_path(next.map, from_piece, here, 40000).empty()) continue; // not joined on (a sharp corner)
                        trial = std::move(next);
                        at = reached;
                        leg_ok = true;
                    }
                }
                whole = leg_ok;
                if (!whole) say("    leg %d of %d from %d,%d: none joins on\n", k, legs, at.hx, at.hy);
            }
            if (!whole) {
                say("  %s - %s: no route\n", ta.name.c_str(), tb.name.c_str());
                return rl;
            }
        }
        const CmdResult dep = trial.execute(tool::depot(trial.map, dax, day, ea));
        if (!dep.ok()) {
            say("  %s - %s: depot refused (%s)\n", ta.name.c_str(), tb.name.c_str(), err_text(dep.err));
            return rl;
        }
        // It all builds: for real (the same commands, in the same order).
        w = std::move(trial);
        rl.st_a = pa.id;
        rl.st_b = pb.id;
        rl.depot = dep.id;
        rl.name = ta.name + " - " + tb.name + (rail == kRailMaglev ? " (maglev)" : " (express)");
        // Doubled where it runs on the ground: passing loops (points, an exit signal on each track).
        if (rail != kRailMaglev && !no_double) {
            const auto piece_at_node = [&](tool::Node n, Axis ax, bool first) {
                // The platform's end piece at node n.
                const i32 x = ax == kAxisEW ? (first ? n.hx / 2 : n.hx / 2 - 1) : n.hx / 2;
                const i32 y = ax == kAxisNS ? (first ? n.hy / 2 : n.hy / 2 - 1) : n.hy / 2;
                return make_ref(w.map.tile_index(x, y), kLayerSurface, axis_piece(static_cast<u8>(ax)), 0);
            };
            const bool a_first = (na.hx == 2 * sa.x && sa.axis == kAxisEW) || (na.hy == 2 * sa.y && sa.axis == kAxisNS);
            const bool b_first = (nb.hx == 2 * sb.x && sb.axis == kAxisEW) || (nb.hy == 2 * sb.y && sb.axis == kAxisNS);
            const std::vector<PieceRef> r = tool::track_path(w.map, piece_at_node(na, sa.axis, a_first), piece_at_node(nb, sb.axis, b_first), 20000);
            say("  route %zu pieces\n", r.size());
            // The autopilot's passing loops (a loop on a straight run near the middle, an exit signal on each track),
            // up to three of them.
            LineRec rec;
            rec.route = r;
            rec.rail = rail;
            for (int k = 0; k < 3; ++k) {
                rec.loop = false;
                if (!p.build_loop(rec)) break;
                ++rl.doubled;
            }
            const std::string first_why;
            if (rl.doubled == 0) say("  not doubled: %s\n", first_why.empty() ? "no stretch on the ground long enough" : first_why.c_str());
        }
        if (rail != kRailMaglev && rl.doubled == 0) { // single track all the way: one train, no mail
            expresses = 1;
            mails = 0;
        } else if (rail != kRailMaglev) { // termini of one platform: an express and a mail train, passing at the loops
            expresses = 1;
            mails = 1;
        }
        // The line, its expresses, and a mail line on the same track.
        rl.line = w.execute(cmd::create_line()).id;
        w.execute(cmd::set_name(2, rl.line, rl.name.c_str()));
        w.execute(cmd::line_add_stop(rl.line, rl.st_a, 0, 0));
        w.execute(cmd::line_add_stop(rl.line, rl.st_b, 0, 0));
        w.execute(cmd::line_set_consist(rl.line, p.consist_for(Kind::Passengers, rail)));
        int bought = 0;
        for (int k = 0; k < expresses; ++k) bought += w.execute(cmd::buy_train(rl.line, rl.depot)).ok() ? 1 : 0;
        int mailed = 0;
        if (mails > 0) {
            rl.mail = w.execute(cmd::create_line()).id;
            w.execute(cmd::set_name(2, rl.mail, (ta.name + " - " + tb.name + " (mail)").c_str()));
            w.execute(cmd::line_add_stop(rl.mail, rl.st_a, 0, 0));
            w.execute(cmd::line_add_stop(rl.mail, rl.st_b, 0, 0));
            std::vector<i32> mail = p.consist_for(Kind::Passengers, rail);
            for (std::size_t k = 1; k + 1 < mail.size(); ++k)
                for (std::size_t vi = 0; vi < c.vehicles.size(); ++vi)
                    if (c.vehicles[vi].mode == kModeRail && c.vehicles[vi].cargo == c.mail && c.vehicles[vi].on_sale(year)) {
                        mail[k] = static_cast<i32>(vi);
                        break;
                    }
            w.execute(cmd::line_set_consist(rl.mail, mail));
            for (int k = 0; k < mails; ++k) mailed += w.execute(cmd::buy_train(rl.mail, rl.depot)).ok() ? 1 : 0;
        }
        say("  %s: %d stretches doubled, %d trains, %d mail; %s, %s; depot at map %d,%d m\n", rl.name.c_str(), rl.doubled, bought, mailed, where(w, rl.st_a).c_str(), where(w, rl.st_b).c_str(), dax * 8 + 4, day * 8 + 4);
        rl.ok = bought > 0;
        return rl;
    };
    struct TPair {
        u32 a, b;
        i64 score;
    };
    // Pairs among the biggest towns, `dmin` to `dmax` tiles apart: the bigger towns first, then the nearer.
    const auto pairs_from = [&](std::size_t na, std::size_t nb, i32 dmin, i32 dmax) {
        std::vector<TPair> v;
        for (std::size_t ia = 0; ia < std::min(towns.size(), na); ++ia)
            for (std::size_t ib = 0; ib < std::min(towns.size(), nb); ++ib) {
                if (ib == ia) continue;
                const i32 d = cheb(w.towns.at(towns[ia]), w.towns.at(towns[ib]));
                if (d < dmin || d > dmax) continue;
                v.push_back(TPair{towns[ia], towns[ib], static_cast<i64>(d)});
            }
        std::sort(v.begin(), v.end(), [](const TPair& x, const TPair& y) { return x.score < y.score; });
        return v;
    };

    // ---- 1. The trunk ------------------------------------------------------------------------------------------
    std::vector<u32> trunk_lines;
    if (!port_only) {
        const std::vector<TPair> tp = pairs_from(3, 40, 90, 700);
        say("trunk: %zu candidate pairs\n", tp.size());
        for (std::size_t pi = 0; pi < tp.size() && pi < 5 && trunk_lines.empty(); ++pi) {
            const RailLine rl = build_rail(tp[pi].a, tp[pi].b, kRailPlain, 3, 2);
            if (!rl.ok) continue;
            trunk_lines.push_back(rl.line);
            if (rl.mail != kNoId) trunk_lines.push_back(rl.mail);
        }
        if (trunk_lines.empty()) say("trunk: none built\n");
    }

    // ---- 2. The sea port ----------------------------------------------------------------------------------------------
    // Two new sea quays on one coast, 150 to 300 tiles apart: by the biggest town near the sea, and a point along the
    // shore from it; a shipyard by the first; a ferry, a coaster, a tanker and (from its year) a container ship.
    {
        const auto sea = [&](i32 x, i32 y) { return w.map.has_tile(x, y) && water_class(w.map, x, y) >= kWaterSea; };
        // The coast shelves: beside dry land the water is 2 m deep at most (river class), the sea's 3 m lies further out;
        // a quay faces water of the depth its ships need, so on this coast it takes river-class ships (coasters,
        // tankers, bulk ships, steamers), not the sea-only ferry and container ship.
        const auto deep2 = [&](i32 x, i32 y) { return w.map.has_tile(x, y) && water_class(w.map, x, y) >= kWaterRiver; };
        const auto dry = [&](i32 x, i32 y) { return w.map.has_tile(x, y) && w.map.tile(x, y).ground != static_cast<u8>(Ground::Water); };
        // Sea-front land on a coarse grid: (x, y) of a dry tile with sea beside it.
        std::vector<std::pair<i32, i32>> shore;
        std::vector<i32> open_of; // open sea round each (of 81 samples)
        for (i32 y = 4; y < w.map.height() - 4; y += 3)
            for (i32 x = 4; x < w.map.width() - 4; x += 3) {
                if (!dry(x, y)) continue;
                const auto wet1 = [&](i32 xx, i32 yy) { return w.map.has_tile(xx, yy) && w.map.tile(xx, yy).ground == static_cast<u8>(Ground::Water); };
                if (!(wet1(x + 1, y) || wet1(x - 1, y) || wet1(x, y + 1) || wet1(x, y - 1))) continue; // (any water: a harbour is dredged)
                (void)deep2;
                i32 open = 0; // open sea round it (not a pond the map calls sea): 20 of 81 samples 5 tiles apart
                for (i32 dy = -20; dy <= 20; dy += 5)
                    for (i32 dx = -20; dx <= 20; dx += 5) open += sea(x + dx, y + dy) ? 1 : 0;
                shore.emplace_back(x, y); // (an estuary bank, a river mouth: ships find out whether they reach the sea)
                open_of.push_back(open);
            }
        say("port: %zu sea-front points\n", shore.size());
        {
            // Where the water is: shore points by water class, and the sea's extent by 512-tile squares.
            i32 by_cls[8] = {};
            std::map<i32, i32> sea_sq;
            for (i32 y = 4; y < w.map.height() - 4; y += 4)
                for (i32 x = 4; x < w.map.width() - 4; x += 4) {
                    if (!w.map.has_tile(x, y)) continue;
                    const u8 wc = water_class(w.map, x, y);
                    if (wc < 8) ++by_cls[wc];
                    if (wc >= kWaterSea) ++sea_sq[(y / 512) * 8 + x / 512];
                }
            say("port: water tiles (every 4th) by class: 0:%d 1:%d 2:%d 3:%d 4:%d\n", by_cls[0], by_cls[1], by_cls[2], by_cls[3], by_cls[4]);
            for (const auto& [k, n] : sea_sq) say("port:   sea in square x %d-%d, y %d-%d: %d\n", (k % 8) * 512, (k % 8) * 512 + 511, (k / 8) * 512, (k / 8) * 512 + 511, n);
        }
        const auto quay_at = [&](const World& ww, i32 x, i32 y) {
            Industry fake;
            fake.type = 0;
            fake.x = static_cast<i16>(x);
            fake.y = static_cast<i16>(y);
            return water_pilot::quay_for(ww, fake, static_cast<u8>(kWaterRiver), nullptr, 4);
        };
        // Harbours (world's rule for new regions, f718d8f8, done here on a finished save): from a low dry shore tile on
        // the open sea, a channel three tiles wide dredged straight out to where the sea is 3 m deep of itself; a quay
        // on that tile facing out, a shipyard beside it.
        const auto wet = [&](i32 x, i32 y) { return w.map.has_tile(x, y) && w.map.tile(x, y).ground == static_cast<u8>(Ground::Water); };
        struct Harbour {
            bool ok = false;
            Command quay, yard;
            i32 x = 0, y = 0;
        };
        const auto harbour_at = [&](World& ww, i32 x, i32 y) {
            Harbour h;
            for (int e = 0; e < 4 && !h.ok; ++e) {
                const i32 ex = kEdgeDx[e], ey = kEdgeDy[e], px = ey != 0 ? 1 : 0, py = ex != 0 ? 1 : 0;
                if (!wet(x + ex, y + ey) || !wet(x + 2 * ex, y + 2 * ey) || !wet(x + 3 * ex, y + 3 * ey)) continue;
                if (ww.map.tile_high(x, y) - ww.map.tile(x + ex, y + ey).water_level > 3) continue;
                World trial = ww;
                Map& m = trial.map;
                std::vector<std::pair<i32, i32>> lowered;
                const auto wetm = [&m](i32 xx, i32 yy) { return m.has_tile(xx, yy) && m.tile(xx, yy).ground == static_cast<u8>(Ground::Water); };
                int deep_run = 0;
                // water (2026-11-16): and along the quay's face a basin, three tiles out and six to either side, so a long hull
                // lies alongside in water. A channel only as wide as the quay put a 95 m ferry across it, both ends on the beach.
                for (i32 k = 1; k <= 40 && (deep_run < 3 || k <= 3); ++k) {
                    bool all_deep = true;
                    const i32 reach = k <= 3 ? 6 : 1;
                    for (i32 o = -reach; o <= reach; ++o) {
                        const i32 tx = x + ex * k + px * o, ty = y + ey * k + py * o;
                        if (k <= 3 && o != 0 && m.has_tile(tx, ty) && !wetm(tx, ty) && wetm(x + ex * k, y + ey * k)) {
                            // a dry tile of the basin with nothing on it: dug out to the channel's water
                            Tile& t = m.tile(tx, ty);
                            const Tile& c = m.tile(x + ex * k, y + ey * k);
                            if (t.road == 0 && t.track == 0 && t.station == 0 && t.depot == 0 && t.bridge == 0 && (t.flags & kTileBlocked) == 0 &&
                                m.tile_high(tx, ty) - c.water_level <= 2) {
                                t.ground = c.ground;
                                t.ground_var = c.ground_var;
                                t.water_level = c.water_level;
                                t.forest_type = 0;
                                t.forest_density = 0;
                            }
                        }
                        if (!wetm(tx, ty)) continue;
                        for (int c = 0; c < 4; ++c) {
                            const i32 cx = tx + (c & 1), cy = ty + (c >> 1);
                            if (!wetm(cx - 1, cy - 1) || !wetm(cx, cy - 1) || !wetm(cx - 1, cy) || !wetm(cx, cy)) continue;
                            if (m.corner(cx, cy) > 0) {
                                m.set_corner(cx, cy, 0);
                                lowered.emplace_back(cx, cy);
                                all_deep = false;
                            }
                        }
                        if (water_depth(m, tx, ty) < 3) all_deep = false;
                    }
                    deep_run = all_deep ? deep_run + 1 : 0;
                }
                for (int pass = 0; pass < 4; ++pass)
                    for (const auto& cc : lowered) {
                        i32 need = 0;
                        static const i32 dx4[4] = {1, -1, 0, 0}, dy4[4] = {0, 0, 1, -1};
                        for (int k = 0; k < 4; ++k)
                            if (m.has_corner(cc.first + dx4[k], cc.second + dy4[k])) need = std::max(need, m.corner(cc.first + dx4[k], cc.second + dy4[k]) - kMaxCornerStep);
                        if (m.corner(cc.first, cc.second) < need) m.set_corner(cc.first, cc.second, need);
                    }
                ++trial.land_revision;
                Command q;
                for (i32 len = 3; len >= 1 && q.type != CmdType::BuildQuay; --len) {
                    const Command c2 = cmd::build_quay(x, y, e, len, -2);
                    if (trial.plan(c2).ok()) q = c2;
                }
                if (q.type != CmdType::BuildQuay) continue;
                World t2 = trial;
                if (!t2.execute(q).ok()) continue;
                Command yd;
                for (const i32 o : {1, -1, 2, -2, 3, -3})
                    for (int r2 = 0; r2 < 4 && yd.type != CmdType::BuildShipyard; ++r2) {
                        const Command c3 = cmd::build_shipyard(x + px * o * 2, y + py * o * 2, r2);
                        if (t2.plan(c3).ok()) yd = c3;
                    }
                if (yd.type != CmdType::BuildShipyard) yd = water_pilot::yard_near(t2, x, y);
                if (yd.type != CmdType::BuildShipyard) continue;
                ww = std::move(trial); // the channel, for real
                h = Harbour{true, q, yd, x, y};
            }
            return h;
        };
        // A: on the open coast, nearest a town (the bigger first); B: 150 to 300 tiles along the shore from A.
        std::vector<std::pair<i64, std::size_t>> order;
        for (std::size_t k = 0; k < shore.size(); ++k) {
            if (open_of[k] < 20) continue;
            i64 score = 1000000000;
            for (std::size_t ti = 0; ti < towns.size() && ti < 80; ++ti) {
                const Town& t = w.towns.at(towns[ti]);
                const i64 d = std::max(std::abs(shore[k].first - t.cx), std::abs(shore[k].second - t.cy));
                if (d <= 60) score = std::min<i64>(score, static_cast<i64>(ti) * 100 + d);
            }
            order.emplace_back(score, k);
        }
        std::sort(order.begin(), order.end());
        say("port: %zu open-coast points\n", order.size());
        bool made = false;
        for (std::size_t oi = 0; oi < order.size() && oi < 12 && !made; ++oi) {
            const auto [ax, ay] = shore[order[oi].second];
            World trial = w;
            const Harbour ha = harbour_at(trial, ax, ay);
            if (!ha.ok) continue;
            std::string a_name;
            {
                i64 bd = -1;
                for (std::size_t ti = 0; ti < towns.size() && ti < 80; ++ti) {
                    const Town& t = w.towns.at(towns[ti]);
                    const i64 d = std::max(std::abs(ax - t.cx), std::abs(ay - t.cy));
                    if (bd < 0 || d < bd) {
                        bd = d;
                        a_name = t.name;
                    }
                }
            }
            std::vector<std::size_t> far;
            for (std::size_t k = 0; k < shore.size(); ++k) {
                const i32 d = std::max(std::abs(shore[k].first - ax), std::abs(shore[k].second - ay));
                if (open_of[k] >= 20 && d >= 150 && d <= 300) far.push_back(k);
            }
            std::sort(far.begin(), far.end(), [&](std::size_t u, std::size_t v) {
                const i32 du = std::abs(std::max(std::abs(shore[u].first - ax), std::abs(shore[u].second - ay)) - 220);
                const i32 dv = std::abs(std::max(std::abs(shore[v].first - ax), std::abs(shore[v].second - ay)) - 220);
                return du != dv ? du < dv : u < v;
            });
            std::vector<std::pair<std::string, i32>> ships;
            for (const char* cg : {"passengers", "coal", "oil", "goods"}) {
                const int ci = c.find_cargo(cg);
                if (ci < 0) continue;
                const i32 sh = water_pilot::ship_for(c, ci, year, kWaterSea);
                if (sh >= 0 && c.vehicles[static_cast<std::size_t>(sh)].waters >= kWaterRiver) ships.emplace_back(cg, sh);
            }
            for (std::size_t vi = 0; vi < c.vehicles.size(); ++vi)
                if (c.vehicles[vi].mode == kModeWater && c.vehicles[vi].on_sale(year) && c.vehicles[vi].id.find("container") != std::string::npos && c.vehicles[vi].waters >= kWaterRiver) {
                    ships.emplace_back("containers", static_cast<i32>(vi));
                    break;
                }
            for (std::size_t fi = 0; fi < far.size() && fi < 10 && !made; ++fi) {
                World t2 = trial;
                const Harbour hb = harbour_at(t2, shore[far[fi]].first, shore[far[fi]].second);
                if (!hb.ok) continue;
                const u32 sa = t2.execute(ha.quay).id, sb = t2.execute(hb.quay).id, ry = t2.execute(ha.yard).id;
                if (sa == kNoId || sb == kNoId || ry == kNoId) continue;
                std::vector<std::pair<std::string, i32>> sailing;
                std::string why;
                for (const auto& f : ships) {
                    bool ok = true;
                    for (const u32 st : {sa, sb}) {
                        const u32 line = t2.execute(cmd::create_line()).id;
                        t2.execute(cmd::line_add_stop(line, st, 0, 0));
                        t2.execute(cmd::line_add_stop(line, st, 0, 0));
                        t2.execute(cmd::line_set_consist(line, {f.second}));
                        const Plan pl = t2.plan(cmd::buy_ship(line, ry));
                        if (!pl.ok() && ok) {
                            ok = false;
                            why += (why.empty() ? "" : "; ") + c.vehicles[static_cast<std::size_t>(f.second)].id + ": " + (pl.problems.empty() ? "?" : err_text(pl.problems[0].code));
                        }
                        t2.execute(cmd::delete_line(line));
                    }
                    if (ok) sailing.push_back(f);
                }
                say("port: harbours at %d,%d (%s) and %d,%d: %zu of %zu ships sail both%s%s\n", ax, ay, a_name.c_str(), hb.x, hb.y, sailing.size(), ships.size(), why.empty() ? "" : "; ", why.c_str());
                if (sailing.empty()) continue;
                for (const auto& f : sailing) {
                    const u32 line = t2.execute(cmd::create_line()).id;
                    t2.execute(cmd::line_add_stop(line, sa, 0, 0));
                    t2.execute(cmd::line_add_stop(line, sb, 0, 0));
                    t2.execute(cmd::set_name(2, line, (a_name + " harbour (" + f.first + ")").c_str()));
                    t2.execute(cmd::line_set_consist(line, {f.second}));
                    const bool ok = t2.execute(cmd::buy_ship(line, ry)).ok();
                    say("port: %s %s; harbours at map %d,%d m and %d,%d m\n", c.vehicles[static_cast<std::size_t>(f.second)].id.c_str(), ok ? "sails" : "not bought", ax * 8 + 4, ay * 8 + 4, hb.x * 8 + 4, hb.y * 8 + 4);
                }
                w = std::move(t2);
                made = true;
            }
        }
        if (!made) say("port: none\n");
    }

    // ---- 3. The maglev ------------------------------------------------------------------------------------------
    if (year >= 2030 && !towns.empty() && !port_only) {
        const std::vector<TPair> mp = pairs_from(3, 40, 90, 700);
        bool made = false;
        for (std::size_t pi = 0; pi < mp.size() && pi < 10 && !made; ++pi) {
            const RailLine rl = build_rail(mp[pi].a, mp[pi].b, kRailMaglev, 1, 0); // (one guideway, no loops: one train)
            if (!rl.ok) continue;
            trunk_lines.push_back(rl.line);
            made = true;
        }
        if (!made) say("maglev: none built\n");
    }

    // ---- Ten minutes of play, and the checks ---------------------------------------------------------------------
    w.companies[0].unlimited = unlimited_before;
    w.companies[0].money = std::max<i64>(money_before, 20000000);
    const i64 money0 = w.companies[0].money;
    const std::size_t events0 = w.events.size();
    for (u32 t = 0; t < 10u * 60u * 30u; ++t) {
        w.step();
        if (w.events.size() > 200000) w.events.erase(w.events.begin(), w.events.begin() + 100000);
    }
    int crashes = 0, stuck = 0, deadlocked = 0, trunk_trains = 0, trunk_moving = 0;
    for (std::size_t k = std::min(events0, w.events.size()); k < w.events.size(); ++k) crashes += w.events[k].type == EventType::TrainCrashed;
    for (u32 i = 0; i < w.trains.slot_count(); ++i) {
        if (!w.trains.alive_at(i)) continue;
        const Train& t = w.trains.at(i);
        stuck += t.state == TrainState::NoRoute || t.reason == WaitReason::NoRoute;
        deadlocked += t.reason == WaitReason::Deadlocked;
        if (std::find(trunk_lines.begin(), trunk_lines.end(), t.line) != trunk_lines.end()) {
            ++trunk_trains;
            trunk_moving += t.odometer_mm > 1000000; // it has run a kilometre or more
            say("  train %u on line %u: state %d reason %d, %lld m run, blocked by %u\n", w.trains.id_at(i), t.line, static_cast<int>(t.state), static_cast<int>(t.reason),
                static_cast<long long>(t.odometer_mm / 1000), t.blocked_by);
        }
    }
    int ships_stuck = 0, ships_n = 0;
    for (u32 i = 0; i < w.ships.slot_count(); ++i) {
        if (!w.ships.alive_at(i)) continue;
        ++ships_n;
        ships_stuck += w.ships.at(i).state == ShipState::NoRoute;
    }
    say("ships: %d, %d with no route\n", ships_n, ships_stuck);
    const i64 money1 = w.companies[0].money;
    say("after ten minutes: %d crashes, %d trains with no route, %d deadlocked, trunk %d of %d trains have run a km, money %lld -> %lld (%s)\n", crashes, stuck, deadlocked,
        trunk_moving, trunk_trains, static_cast<long long>(money0), static_cast<long long>(money1), money1 > money0 ? "rising" : "FALLING");
    std::vector<u8> out;
    w.save_snapshot(out);
    if (!write_file(argv[3], out.data(), out.size())) {
        say("cannot write %s\n", argv[3]);
        return 1;
    }
    say("saved %s\n", argv[3]);
    if (g_log != nullptr) std::fclose(g_log);
    return 0;
}
