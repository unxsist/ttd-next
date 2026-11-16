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
    {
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

    // ---- 2. The sea port ------------------------------------------------------------------------------------------
    {
        bool made = false;
        const auto town_quay = [&](const Town& t) {
            Industry fake;
            fake.type = 0;
            const IndustryType& it = c.industries[0];
            fake.x = static_cast<i16>(t.cx - it.fp_w / 2);
            fake.y = static_cast<i16>(t.cy - it.fp_h / 2);
            return water_pilot::quay_for(w, fake, static_cast<u8>(kWaterSea), nullptr, 60);
        };
        std::vector<std::pair<u32, Command>> quays; // towns with a sea quay within reach
        for (const u32 slot : towns) {
            const Command q = town_quay(w.towns.at(slot));
            if (q.type == CmdType::BuildQuay) quays.emplace_back(slot, q);
            if (quays.size() >= 24) break;
        }
        say("port: %zu towns with a sea quay in reach\n", quays.size());
        const i32 ferry = water_pilot::ship_for(c, c.passengers, year, kWaterSea);
        const i32 goods = c.find_cargo("goods"), oil = c.find_cargo("oil");
        for (std::size_t i = 0; i < quays.size() && !made; ++i)
            for (std::size_t j = i + 1; j < quays.size() && !made; ++j) {
                const Town& ta = w.towns.at(quays[i].first);
                const Town& tb = w.towns.at(quays[j].first);
                if (cheb(ta, tb) < 50) continue;
                World trial = w;
                const u32 sa = trial.execute(quays[i].second).id, sb = trial.execute(quays[j].second).id;
                if (sa == kNoId || sb == kNoId) continue;
                const Command yc = water_pilot::yard_near(trial, quays[i].second.a[0], quays[i].second.a[1]);
                if (yc.type != CmdType::BuildShipyard) continue;
                const u32 yard = trial.execute(yc).id;
                std::vector<std::pair<std::string, i32>> fleet; // (cargo name, ship type)
                if (ferry >= 0) fleet.emplace_back("passengers", ferry);
                for (const i32 cg : {goods, oil})
                    if (cg >= 0) {
                        const i32 sh = water_pilot::ship_for(c, cg, year, kWaterSea);
                        if (sh >= 0) fleet.emplace_back(c.cargo[static_cast<std::size_t>(cg)].id, sh);
                    }
                // Container ships, from their year.
                for (std::size_t vi = 0; vi < c.vehicles.size(); ++vi)
                    if (c.vehicles[vi].mode == kModeWater && c.vehicles[vi].on_sale(year) && c.vehicles[vi].id.find("container") != std::string::npos) {
                        fleet.emplace_back("containers", static_cast<i32>(vi));
                        break;
                    }
                bool reach = false;
                for (const auto& f : fleet) reach = reach || water_pilot::reaches_both(trial, yard, sa, sb, f.second);
                say("port: %s - %s (%d tiles): %zu ships, %s\n", ta.name.c_str(), tb.name.c_str(), cheb(ta, tb), fleet.size(), reach ? "a ship reaches both" : "none reaches both");
                if (!reach) continue;
                // For real.
                const u32 ra = w.execute(quays[i].second).id, rb = w.execute(quays[j].second).id, ry = w.execute(yc).id;
                for (const auto& f : fleet) {
                    const u32 line = w.execute(cmd::create_line()).id;
                    w.execute(cmd::line_add_stop(line, ra, 0, 0));
                    w.execute(cmd::line_add_stop(line, rb, 0, 0));
                    w.execute(cmd::set_name(2, line, (ta.name + " - " + tb.name + " (" + f.first + ")").c_str()));
                    w.execute(cmd::line_set_consist(line, {f.second}));
                    const bool ok = w.execute(cmd::buy_ship(line, ry)).ok();
                    say("port: %s %s between %s and %s\n", c.vehicles[static_cast<std::size_t>(f.second)].id.c_str(), ok ? "bought" : "not bought", where(w, ra).c_str(), where(w, rb).c_str());
                }
                made = true;
            }
        if (!made) say("port: no pair of sea quays a ship can sail between\n");
    }

    // ---- 3. The maglev ------------------------------------------------------------------------------------------
    if (year >= 2030 && !towns.empty()) {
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
