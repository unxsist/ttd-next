// mapgen: builds the Hollowbrook map for the M1 diorama (docs/m1-diorama.md)
// and writes content/maps/hollowbrook.wbmap.
//
//   mapgen [--out <file.wbmap>] [--content <dir>]
//
// The land is sculpted here from named features (hills, the river's course,
// the pond) with a little seeded noise; everything built on it goes through the
// simulation's own commands, so the map cannot contain anything the game rules
// forbid. The committed .wbmap is the source of truth: this tool records how it
// was made and lets it be changed deliberately.
//
// The place, in tiles (x east, y north, 64 x 64). The camera looks north-east,
// so the south-west is the foreground and the north-east the far distance.
//   river     in at the west edge (y 46), down through the meadows into the mill
//             pond (x 9..28, y 32..40), over the weir at x 29, then narrow and fast
//             past the village, a wide slow reach with an island (x 48, y 31), out east
//   railway   clockwise. Station on column 22 (y 12..24), an S-bend onto the
//             viaduct (column 25, y 31..40), a long diagonal up through a cutting to
//             row 52, the tunnel (x 38..46), down the east side with an S-bend along
//             the river, the low bridge (column 52, y 23..27), a long diagonal through
//             the ridge cutting, the south side with an S-bend (row 7 to row 4)
//   village   east of the station on a terrace 6 m over the pond: x 23..43, y 8..30
//   windmill  on a knoll west of the goods yard: tiles 13..14, 16..17
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "wb/mapfile.h"
#include "wb/present/object.h"
#include "wb/present/terrain.h"
#include "wb/present/track_geom.h"
#include "wb/text.h"
#include "wb/turtle.h"
#include "wb/world.h"

using namespace wb;

namespace {

constexpr int kW = 64;
constexpr int kH = 64;
constexpr u64 kSeed = 19050512; // 12 May 1905
constexpr int kTerrace = 9;     // the station, the village, the land south of the valley
constexpr int kWater = 3;       // the river above the weir and the mill pond
constexpr int kWaterLow = 2;    // below the weir
constexpr int kPoolLevel = 7;   // the field pond in its hollow
constexpr double kWeirX = 29.0;
constexpr int kRoadBridgeX = 33;    // Bridge Street's column; the river bed under the arch is corner row 36
constexpr int kRoadBridgeRow = 36;
constexpr int kRoadBridgeRise = 3;  // the lane's level above the water at the bridge (bridge_road_stone_a needs 1.9 m to its springing)

// ---- Small maths ---------------------------------------------------------------
double smooth(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3 - 2 * t);
}
double hash01(int x, int y, int salt) { return (hash3(static_cast<u32>(x), static_cast<u32>(y), static_cast<u32>(salt)) & 0xFFFFFF) / 16777215.0; }
double vnoise(double x, double y, int salt) {
    const double fx = std::floor(x);
    const double fy = std::floor(y);
    const int ix = static_cast<int>(fx);
    const int iy = static_cast<int>(fy);
    const double u = smooth(x - fx);
    const double v = smooth(y - fy);
    return (hash01(ix, iy, salt) * (1 - u) + hash01(ix + 1, iy, salt) * u) * (1 - v) + (hash01(ix, iy + 1, salt) * (1 - u) + hash01(ix + 1, iy + 1, salt) * u) * v;
}
double fbm(double x, double y, int salt) { return (vnoise(x, y, salt) + 0.5 * vnoise(x * 2.1, y * 2.1, salt + 1) + 0.25 * vnoise(x * 4.3, y * 4.3, salt + 2)) / 1.75 - 0.5; }
double gauss(double d) { return std::exp(-d * d); }

// ---- Water ---------------------------------------------------------------------
// A water course is a line of points with a half width at each; a water body is a
// signed distance to its shore, in tiles (negative inside). Corner heights near the
// water follow from that distance, so the banks curve with the river, not the grid.
struct Reach {
    double x, y, half;
};
double d_course(const Reach* p, int n, double cx, double cy) {
    double best = 99.0;
    for (int i = 0; i + 1 < n; ++i) {
        const double dx = p[i + 1].x - p[i].x;
        const double dy = p[i + 1].y - p[i].y;
        const double t = std::clamp(((cx - p[i].x) * dx + (cy - p[i].y) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
        best = std::min(best, std::hypot(cx - p[i].x - dx * t, cy - p[i].y - dy * t) - (p[i].half + (p[i + 1].half - p[i].half) * t));
    }
    return best;
}
double d_ellipse(double cx, double cy, double ex, double ey, double rx, double ry) { return (std::hypot((cx - ex) / rx, (cy - ey) / ry) - 1.0) * std::min(rx, ry); }

// Above the weir: the river comes in from the west in three bends, narrow and quick at the
// second, and opens into the mill pond; a reedy backwater runs off the pond's south-west corner.
const Reach kUpper[] = {{-4.0, 46.6, 1.2}, {2.5, 45.6, 1.1}, {6.6, 43.0, 0.75}, {8.4, 40.0, 1.0}, {6.9, 37.4, 1.5}, {9.6, 35.6, 1.7}, {13.0, 35.4, 2.2}};
const Reach kNeck[] = {{19.0, 36.0, 3.3}, {23.0, 36.0, 2.8}, {29.4, 36.0, 2.8}}; // under the viaduct, to the weir
const Reach kBackwater[] = {{12.6, 33.0, 1.0}, {10.2, 31.0, 0.75}, {9.0, 29.2, 0.5}};
// Below the weir: a narrow fast run past the village (8 m under the road bridge at x = 33),
// two bends, a wide slow reach with an island, then east under the railway and away.
const Reach kLower[] = {{29.0, 36.0, 2.6}, {30.6, 36.0, 1.0}, {32.0, 36.0, 0.5}, {34.6, 36.0, 0.5}, {36.2, 36.7, 0.9}, {38.6, 38.5, 1.0}, {42.0, 39.4, 1.1},
                        {45.6, 38.4, 1.2}, {48.0, 35.2, 1.6}, {48.4, 31.6, 2.5}, {48.7, 28.4, 1.9}, {50.4, 26.0, 1.2}, {53.0, 25.4, 1.1}, {57.0, 25.9, 1.0},
                        {61.0, 24.2, 1.2}, {68.0, 24.6, 1.3}};
constexpr int kLowerN = static_cast<int>(sizeof(kLower) / sizeof(kLower[0]));

double d_upper(double cx, double cy) {
    double d = std::min({d_course(kUpper, 7, cx, cy), d_course(kNeck, 3, cx, cy), d_course(kBackwater, 3, cx, cy), d_ellipse(cx, cy, 16.4, 36.1, 7.6, 4.3),
                         d_ellipse(cx, cy, 11.6, 34.0, 3.6, 2.3)});
    d = std::max(d, 1.25 - std::hypot(cx - 15.4, cy - 37.3)); // the island in the pond
    if (cx > kWeirX) d = std::max(d, cx - kWeirX);
    return d;
}
double d_lower(double cx, double cy) {
    double d = d_course(kLower, kLowerN, cx, cy);
    d = std::max(d, 1.0 - std::hypot(cx - 48.4, (cy - 31.4) * 0.8)); // the island in the slow reach
    if (cx < kWeirX) d = std::max(d, kWeirX - cx);
    return d;
}
double d_pool(double cx, double cy) { return std::hypot((cx - 7.4) * 0.85, (cy - 13.0) * 1.1) - 1.7; } // the field pond

// The height a corner must have because of water, or -1.
int water_corner(double cx, double cy) {
    const auto shape = [](double d, int level) { return d < -0.6 ? level - 2 : (d < 0.0 ? level - 1 : (d < 0.55 ? level + 1 : -1)); };
    if (cx == kWeirX && std::fabs(cy - 36.0) < 2.7) return kWater; // the crest of the weir
    // The tail pool is as wide as the weir with its two end pieces (y 264..312): the bed is low
    // under both of them, so tiles (29, 33) and (29, 38) are water like the four between.
    if (cx == kWeirX + 1 && (cy == 34.0 || cy == 38.0)) return kWaterLow - 1;
    // The stone road bridge (column 33, the arch over corner row 36). Its arch springs 1.9 m
    // below the road and the water must stand below that, so the lane crosses 3 m above the
    // river: the bank corners at both ends of the bridge are raised into an approach.
    if ((cx == kRoadBridgeX || cx == kRoadBridgeX + 1) && (cy == kRoadBridgeRow - 1 || cy == kRoadBridgeRow + 1)) return kWaterLow + kRoadBridgeRise;
    int h = -1;
    for (const int v : {shape(d_upper(cx, cy), kWater), shape(d_lower(cx, cy), kWaterLow), shape(d_pool(cx, cy), kPoolLevel)})
        if (v >= 0 && (h < 0 || v < h)) h = v;
    return h;
}

// The water level a tile would have if it is wet (the caller checks that some corner is below it).
int water_level_near(int x, int y) {
    const double cx = x + 0.5;
    const double cy = y + 0.5;
    if (d_pool(cx, cy) < 0.5) return kPoolLevel;
    if (x >= static_cast<int>(kWeirX)) return d_lower(cx, cy) < 0.5 ? kWaterLow : 0;
    return d_upper(cx, cy) < 0.5 ? kWater : 0;
}

// ---- The natural land, in levels, at any corner (also beyond the map) ----------------
// Named features, south-west (the foreground) to north-east (the far distance).
double natural(double cx, double cy) {
    double h = kTerrace;
    // The valley side north of the river climbs to the wooded ridge.
    const double n = cy - 43.0;
    if (n > 0) h += 0.50 * n + 0.014 * n * n;
    if (h > 19.5) h = 19.5 + (h - 19.5) * 0.35;
    // The spur the tunnel goes under comes down from the ridge towards the river.
    h += 7.6 * gauss((cx - 42.0) / 4.4) * smooth((cy - 45.0) / 5.0);
    // The north-west hill above the pond wood, and the east hill the line runs under.
    h += 4.5 * smooth((15.0 - cx) / 12.0) * smooth((cy - 45.0) / 8.0);
    h += 4.0 * smooth((cx - 56.5) / 6.0) * smooth((cy - 29.0) / 7.0) * smooth((52.0 - cy) / 8.0);
    // The ridge in the south-east that the line cuts through: it runs north-west to south-east.
    {
        const double along = ((cx - 48.0) - (cy - 11.5)) * 0.7071;
        const double across = ((cx - 48.0) + (cy - 11.5)) * 0.7071;
        h += 4.6 * gauss(across / 2.6) * smooth((7.5 - std::fabs(along)) / 4.0);
    }
    // The mill knoll, the church's rise, the downs in the south-west corner, a low swell in the south.
    const double kr = std::hypot(cx - 14.0, cy - 17.0) / 5.6;
    if (kr < 1.0) h += 6.4 * (1 - kr * kr) * (1 - kr * kr);
    h += 2.4 * gauss(std::hypot(cx - 39.0, cy - 22.5) / 3.6);
    h += 3.4 * smooth((11.0 - cx) / 11.0) * smooth((8.0 - cy) / 8.0);
    h += 1.6 * gauss(std::hypot((cx - 38.0) / 7.0, (cy - 1.0) / 3.5));
    h -= 1.3 * gauss(std::hypot((cx - 12.0) / 6.0, (cy - 25.0) / 3.0)); // a fold between the knoll and the pond
    // Rolling noise: little on the terrace, more on the hills.
    const double amp = 0.55 + 1.9 * smooth((cy - 44.0) / 12.0);
    h += amp * 2.0 * fbm(cx / 9.0, cy / 9.0, 11) + 0.7 * fbm(cx / 3.7, cy / 3.7, 17);
    // The valley: a flood plain one level above the water, then a gentle rise to the terrace.
    const double du = d_upper(std::min(cx, kWeirX), cy);
    const double dl = d_lower(std::max(cx, kWeirX), cy);
    const double dr = std::max(0.0, std::min(du, dl));
    const double wl = du < dl ? kWater : kWaterLow;
    if (dr < 8.0) {
        const double plain = wl + 1.0 + std::max(0.0, dr - 1.8) * 0.55;
        h = std::min(h, plain + std::max(0.0, h - plain) * smooth(dr / 8.0));
    }
    // The hollow of the field pond.
    const double dp = std::max(0.0, d_pool(cx, cy));
    if (dp < 3.0) h = std::min(h, kPoolLevel + 1.0 + (h - kPoolLevel - 1.0) * smooth(dp / 3.0));
    return std::clamp(h, 1.0, 23.0);
}

// ---- Planning the railway before the land is shaped ----------------------------------
struct TrackTile {
    int x, y;
    Piece piece;
    u32 dir;
    int lv_in, lv_out;
    int layer; // kLayerSurface, kLayerBridge, kLayerTunnel
};

struct Route {
    Turtle t;
    int level;
    std::vector<TrackTile> tiles;
    void go(int n, int layer, int slope) {
        for (int i = 0; i < n; ++i) {
            TurtleStep s;
            if (!t.advance(s)) {
                std::fprintf(stderr, "mapgen: the route makes an impossible move\n");
                std::exit(1);
            }
            tiles.push_back({s.x, s.y, s.piece, s.dir, level, level + slope, layer});
            level += slope;
        }
    }
    void fwd(int n) { go(n, kLayerSurface, 0); }
    void up(int n) { go(n, kLayerSurface, 1); }
    void down(int n) { go(n, kLayerSurface, -1); }
    void bridge(int n) { go(n, kLayerBridge, 0); }
    void tunnel(int n) { go(n, kLayerTunnel, 0); }
    void left() { t.turn_left(); }
    void right() { t.turn_right(); }
};

struct Gen {
    World w;
    ContentPtr content;
    Rng rng;
    std::vector<int> fixed;  // per corner: a level something needs, or -1
    std::vector<int> height; // per corner
    std::vector<double> track_dist; // per metre cell: distance to the nearest track centre line
    std::vector<char> front;        // per metre cell: within 22 m of the line on the camera's side (south-west of it)
    bool in_front(double x, double y) const {
        const int ix = static_cast<int>(x);
        const int iy = static_cast<int>(y);
        return ix >= 0 && iy >= 0 && ix < kW * 8 && iy < kH * 8 && front[static_cast<std::size_t>(iy) * (kW * 8) + static_cast<std::size_t>(ix)] != 0;
    }
    std::vector<std::pair<double, double>> placed[kW][kH]; // free-standing things per tile: (x, y), radius kept in `radii`
    std::vector<double> radii[kW][kH];
    std::map<std::string, int> counts;
    int failures = 0;

    static std::size_t ci(int x, int y) { return static_cast<std::size_t>(y) * (kW + 1) + static_cast<std::size_t>(x); }
    void fix(int x, int y, int level) {
        if (x < 0 || y < 0 || x > kW || y > kH) return;
        int& f = fixed[ci(x, y)];
        if (f >= 0 && f != level) {
            std::fprintf(stderr, "mapgen: corner %d,%d is wanted at level %d and at level %d\n", x, y, f, level);
            ++failures;
        }
        f = level;
    }
    void fix_tile(int x, int y, int level) {
        fix(x, y, level);
        fix(x + 1, y, level);
        fix(x, y + 1, level);
        fix(x + 1, y + 1, level);
    }
    void fix_rect(int x0, int y0, int x1, int y1, int level) {
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) fix_tile(x, y, level);
    }

    CmdResult run(const Command& c, const char* what) {
        const CmdResult r = w.execute(c);
        if (!r.ok()) {
            std::fprintf(stderr, "mapgen: %s: %s failed: %s (at %d,%d)\n", what, cmd_name(c.type), err_text(r.err), r.x, r.y);
            ++failures;
        }
        return r;
    }
    int type(const char* id) {
        const int t = content->find_object(id);
        if (t < 0) {
            std::fprintf(stderr, "mapgen: object id %s is not in the registry\n", id);
            std::exit(1);
        }
        return t;
    }
    u32 variant() { return rng.next_u32(); }
    // Dice. Everything here draws from one stream, so a change early in the file would re-roll
    // all that follows it: the crops, the hedges, every tree. Work that is changed after the
    // valley was laid out (13 November 2026) therefore draws from a stream of its own, and the
    // main stream is then put back exactly where it stood at that point when the valley was
    // laid out. The four numbers are that stream's state there. Add new work the same way.
    // ---- What things are made of: the boxes from the art sidecars -------------------------
    // (art/export/<kind>/<asset>.json, "bounds": the asset's box in its own frame, metres.)
    struct Box {
        bool ok = false;
        double lo[3] = {-0.3, -0.3, 0.0};
        double hi[3] = {0.3, 0.3, 1.0};
    };
    std::string art_dir = "art/export";
    std::map<std::string, std::string> sidecars; // asset id -> the file's text ("" when there is none)
    const std::string& sidecar(const std::string& asset) {
        const auto found = sidecars.find(asset);
        if (found != sidecars.end()) return found->second;
        std::string text;
        for (const char* kind : {"building", "prop", "nature", "life"})
            if (read_file((art_dir + "/" + kind + "/" + asset + ".json").c_str(), text)) break;
        return sidecars[asset] = text;
    }
    // The numbers after "key": [ ... ] (or one number after "key":), from `from` on. Returns how many were read.
    static int numbers_after(const std::string& text, const char* key, double* out, int want, std::size_t from = 0) {
        const std::size_t k = text.find(std::string("\"") + key + "\"", from);
        if (k == std::string::npos) return 0;
        std::size_t i = text.find(':', k);
        int n = 0;
        while (i != std::string::npos && i < text.size() && n < want) {
            ++i;
            while (i < text.size() && (text[i] == ' ' || text[i] == '[' || text[i] == '\n' || text[i] == ',')) ++i;
            char* end = nullptr;
            const double v = std::strtod(text.c_str() + i, &end);
            if (end == text.c_str() + i) break;
            out[n++] = v;
            i = static_cast<std::size_t>(end - text.c_str());
            if (i < text.size() && text[i] == ']') break;
            --i;
        }
        return n;
    }
    Box box_of(const ObjectType& t) {
        Box b;
        const std::string& text = sidecar(t.asset.empty() ? t.id : t.asset);
        const std::size_t at = text.find("\"bounds\"");
        if (at != std::string::npos && numbers_after(text, "min", b.lo, 3, at) == 3 && numbers_after(text, "max", b.hi, 3, at) == 3) b.ok = true;
        // Moving parts the box above does not hold (the engine adds them from the sidecar's parts):
        // a point lever is its arm, thrown either way; a crossing gate's leaf swings out 3 m.
        if (t.id == "prop_rail_point_lever") {
            b.lo[0] = -0.9, b.hi[0] = 0.9, b.lo[1] = -0.1, b.hi[1] = 0.1, b.hi[2] = 1.3;
        } else if (t.id == "prop_rail_crossing_gate") {
            b.hi[0] = 3.15;
        }
        return b;
    }

    // ---- The loading gauge ---------------------------------------------------------------
    // What a train needs to pass: 1.5 m either side of the centre line from 0.5 m to 4.45 m
    // above the track's base, and on a curve the sweep of the longest coach (13.52 m long on
    // pivots 8.4 m apart): its middle cuts the corner and its ends swing out, about a metre
    // more on this map's 10 to 14 m curves. The numbers and the sweep are the engine's
    // (game/Source/Waybill/Private/WbRailSite.cpp, FWbSiteFit), whose check is the referee.
    struct GaugeAt {
        double x, y, tx, ty;  // a point on a centre line and the direction of travel there
        double left, right;   // how far the gauge reaches to either side of it
        int layer;
    };
    std::vector<GaugeAt> gauge;
    void build_gauge(const present::TrackGeometry& geo) {
        const double step = 0.5;
        const int half_pivots = 8; // 8.4 m / 2, in steps (rounded as the engine rounds it)
        const int half_body = 14;  // 13.52 m / 2, in steps, rounded up
        gauge.clear();
        for (const present::CentreLine& line : geo.lines) {
            const std::vector<present::RailSample>& sm = line.samples;
            if (sm.size() < 2) continue;
            const double len = sm.back().dist;
            const auto at = [&](double d, double& px, double& py, int* layer) { // the line runs on straight past both its ends
                if (d <= 0.0) {
                    px = sm.front().pos.x + sm.front().tangent.x * d;
                    py = sm.front().pos.y + sm.front().tangent.y * d;
                    return;
                }
                if (d >= len) {
                    px = sm.back().pos.x + sm.back().tangent.x * (d - len);
                    py = sm.back().pos.y + sm.back().tangent.y * (d - len);
                    return;
                }
                std::size_t lo = 0;
                std::size_t hi = sm.size() - 1;
                while (hi - lo > 1) {
                    const std::size_t mid = (lo + hi) / 2;
                    if (sm[mid].dist <= d) lo = mid;
                    else hi = mid;
                }
                const double span = sm[hi].dist - sm[lo].dist;
                const double f = span > 1e-9 ? (d - sm[lo].dist) / span : 0.0;
                px = sm[lo].pos.x + (sm[hi].pos.x - sm[lo].pos.x) * f;
                py = sm[lo].pos.y + (sm[hi].pos.y - sm[lo].pos.y) * f;
                if (layer != nullptr) *layer = sm[lo].layer == sm[hi].layer ? static_cast<int>(sm[lo].layer) : static_cast<int>(kLayerSurface);
            };
            const int margin = half_pivots + half_body;
            const int count = static_cast<int>(std::ceil(len / step)) + 1;
            std::vector<std::pair<double, double>> pts(static_cast<std::size_t>(count + 2 * margin));
            for (int i = 0; i < count + 2 * margin; ++i) at((i - margin) * step, pts[static_cast<std::size_t>(i)].first, pts[static_cast<std::size_t>(i)].second, nullptr);
            for (int i = 1; i < count; i += 2) {
                const double d = std::min(i * step, len);
                double px = 0, py = 0, ax = 0, ay = 0, bx = 0, by = 0;
                int layer = kLayerSurface;
                at(d, px, py, &layer);
                if (layer == kLayerTunnel) continue; // in the bore
                at(d - 0.25, ax, ay, nullptr);
                at(d + 0.25, bx, by, nullptr);
                const double tl = std::max(1e-9, std::hypot(bx - ax, by - ay));
                const double tx = (bx - ax) / tl;
                const double ty = (by - ay) / tl;
                double right = 1.5;
                double left = 1.5;
                for (int c = i - half_body; c <= i + half_body; ++c) { // every position of the coach that covers this metre
                    const std::pair<double, double>& a = pts[static_cast<std::size_t>(c - half_pivots + margin)];
                    const std::pair<double, double>& b = pts[static_cast<std::size_t>(c + half_pivots + margin)];
                    const double ul = std::max(1e-9, std::hypot(b.first - a.first, b.second - a.second));
                    const double ux = (b.first - a.first) / ul;
                    const double uy = (b.second - a.second) / ul;
                    const double along = (px - a.first) * ux + (py - a.second) * uy;
                    const double lateral = (a.first + ux * along - px) * ty + (a.second + uy * along - py) * -tx; // to the right of travel
                    right = std::max(right, lateral + 1.5);
                    left = std::max(left, -lateral + 1.5);
                }
                gauge.push_back({px, py, tx, ty, left, right, layer});
            }
        }
    }
    // How far a box reaches into the loading gauge of any track, sideways, in metres: zero or
    // less when it is clear. The box is in the asset's frame, turned by `yaw` (degrees, counter-
    // clockwise) and set at (x, y); `room` is added all round it.
    double into_gauge(const Box& b, double x, double y, double yaw, double room) const {
        if (b.hi[2] < 0.5) return -9.0; // lower than the gauge's floor (a crossing deck)
        const double a = yaw * 3.14159265358979 / 180.0;
        const double ax = std::cos(a);
        const double ay = std::sin(a);
        const double ex = (b.hi[0] - b.lo[0]) / 2 + room;
        const double ey = (b.hi[1] - b.lo[1]) / 2 + room;
        const double mx = (b.hi[0] + b.lo[0]) / 2;
        const double my = (b.hi[1] + b.lo[1]) / 2;
        const double cx = x + ax * mx - ay * my;
        const double cy = y + ay * mx + ax * my;
        const double reach_all = std::hypot(ex, ey);
        double worst = -9.0;
        for (const GaugeAt& g : gauge) {
            if (std::fabs(g.x - cx) > 6.0 + reach_all || std::fabs(g.y - cy) > 6.0 + reach_all) continue;
            const double rx = g.ty; // to the right of travel
            const double ry = -g.tx;
            const double half = (g.left + g.right) / 2;
            const double gx = g.x + rx * (g.right - g.left) / 2;
            const double gy = g.y + ry * (g.right - g.left) / 2;
            const double dx = cx - gx;
            const double dy = cy - gy;
            // Two boxes are apart when they are apart along one of their four sides' directions.
            const double reach_r = ex * std::fabs(ax * rx + ay * ry) + ey * std::fabs(-ay * rx + ax * ry);
            const double reach_t = ex * std::fabs(ax * g.tx + ay * g.ty) + ey * std::fabs(-ay * g.tx + ax * g.ty);
            if (std::fabs(dx * rx + dy * ry) >= half + reach_r || std::fabs(dx * g.tx + dy * g.ty) >= 0.5 + reach_t) continue;
            const double gauge_x = half * std::fabs(rx * ax + ry * ay) + 0.5 * std::fabs(g.tx * ax + g.ty * ay);
            const double gauge_y = half * std::fabs(-rx * ay + ry * ax) + 0.5 * std::fabs(-g.tx * ay + g.ty * ax);
            if (std::fabs(dx * ax + dy * ay) >= ex + gauge_x || std::fabs(-dx * ay + dy * ax) >= ey + gauge_y) continue;
            worst = std::max(worst, half + reach_r - std::fabs(dx * rx + dy * ry));
        }
        return worst;
    }
    // Stand a railway thing beside the track: at the spot nearest to (x, y) where it is clear
    // of every track's loading gauge with `room` to spare. On a curve that is further out than
    // on a straight, by the sweep.
    void lineside(const char* id, double x, double y, double yaw, double room = 0.15) {
        const Box b = box_of(content->objects[static_cast<std::size_t>(type(id))]);
        for (double r = 0.0; r < 5.0; r += 0.1)
            for (int k = 0; k < (r == 0.0 ? 1 : 24); ++k) {
                const double px = x + r * std::cos(k * 0.2618);
                const double py = y + r * std::sin(k * 0.2618);
                if (into_gauge(b, px, py, yaw, room) > 0.0) continue;
                if (r > 0.0) std::printf("lineside: %s asked for at (%.1f, %.1f) stands at (%.1f, %.1f) to clear the loading gauge\n", id, x, y, px, py);
                set(id, px, py, yaw, 0.3);
                return;
            }
        std::fprintf(stderr, "mapgen: no room beside the track for %s near %.1f, %.1f\n", id, x, y);
        ++failures;
    }

    // dice(n): the stream as it stood at the start of block n when the valley was laid out
    // (hollowbrook_dice.inc). Every block begins with one, so no block depends on how many
    // numbers the blocks before it drew.
    void dice(int n) {
        static const u64 kDice[][4] = {
#include "hollowbrook_dice.inc"
        };
        resume(kDice[n][0], kDice[n][1], kDice[n][2], kDice[n][3]);
    }
    // sync(loop, kx, ky): the same for one item of a loop (hollowbrook_sync.inc), found by the
    // loop's number and the item's key. An item without a row is new: it draws on.
    void sync(int loop, int kx, int ky) {
        struct Row {
            int loop, kx, ky;
            u64 s[4];
        };
        static const Row kRows[] = {
#include "hollowbrook_sync.inc"
        };
        if (sync_rows.empty())
            for (const Row& r : kRows) sync_rows[{r.loop, {r.kx, r.ky}}].push_back(&r - kRows);
        const auto found = sync_rows.find({loop, {kx, ky}});
        if (found == sync_rows.end()) return;
        std::size_t& turn = sync_turn[{loop, {kx, ky}}]; // a key met twice takes its rows in turn
        if (turn >= found->second.size()) return;
        const Row& r = kRows[found->second[turn++]];
        resume(r.s[0], r.s[1], r.s[2], r.s[3]);
    }
    std::map<std::pair<int, std::pair<int, int>>, std::vector<std::ptrdiff_t>> sync_rows;
    std::map<std::pair<int, std::pair<int, int>>, std::size_t> sync_turn;
    void side_stream(u64 tag) { rng.seed(kSeed ^ (tag * 0x9E3779B97F4A7C15ull)); }
    // aside(tag, f): things added to a block later. They draw from a stream of their own and
    // leave the main one where it was, so nothing placed after them changes.
    template <typename F>
    void aside(u64 tag, F&& f) {
        const Rng keep = rng;
        side_stream(tag);
        f();
        rng = keep;
    }
    // A figure with a job to do at this spot: here, or at the nearest free spot within 3 m that
    // is open land, clear of the track and not on a tile that carries one. It says so if it moved.
    void post(const char* id, double x, double y, double yaw, double r = 0.4, double track_clear = 3.2) {
        for (double d = 0.0; d < 3.1; d += 0.4)
            for (int k = 0; k < (d > 0.0 ? 12 : 1); ++k) {
                const double px = x + d * std::cos(k * 0.5236);
                const double py = y + d * std::sin(k * 0.5236);
                if (px < 1.0 || py < 1.0 || px > kW * 8 - 1.0 || py > kH * 8 - 1.0) continue;
                const Tile& tl = w.map.tile(static_cast<int>(px / 8), static_cast<int>(py / 8));
                if (tl.track != 0 || static_cast<Ground>(tl.ground) == Ground::Water || (tl.flags & kTileBlocked) != 0 || tdist(px, py) < track_clear) continue;
                // (A tree is its trunk here: a man may stand under its crown. strew() would refuse him.)
                bool free = true;
                for (int ny = std::max(0, static_cast<int>(py / 8) - 1); free && ny <= std::min(kH - 1, static_cast<int>(py / 8) + 1); ++ny)
                    for (int nx = std::max(0, static_cast<int>(px / 8) - 1); free && nx <= std::min(kW - 1, static_cast<int>(px / 8) + 1); ++nx)
                        for (std::size_t n = 0; n < placed[nx][ny].size(); ++n)
                            if (std::hypot(placed[nx][ny][n].first - px, placed[nx][ny][n].second - py) < r + (radii[nx][ny][n] > 2.0 ? 0.5 : radii[nx][ny][n])) {
                                free = false;
                                break;
                            }
                if (!free || !place_yaw(id, px, py, yaw, r)) continue;
                if (d > 0.0) std::printf("post: %s asked for at (%.1f, %.1f) stands at (%.1f, %.1f)\n", id, x, y, px, py);
                return;
            }
        std::fprintf(stderr, "mapgen: no room for %s near %.1f, %.1f\n", id, x, y);
        ++failures;
    }
    // A few small animals about a yard or a field: hens, rooks, starlings.
    void scatter(const char* id, double cx, double cy, double sx, double sy, int n, double r = 0.25) {
        for (int tries = 0, made = 0; tries < n * 40 && made < n; ++tries) {
            const double x = cx + (rng.below(2001) / 1000.0 - 1.0) * sx;
            const double y = cy + (rng.below(2001) / 1000.0 - 1.0) * sy;
            if (strew(id, x, y, any_yaw(), r)) ++made;
        }
    }
    void resume(u64 a, u64 b, u64 c, u64 d) {
        rng.s[0] = a;
        rng.s[1] = b;
        rng.s[2] = c;
        rng.s[3] = d;
    }
    // Crown radius of a tree (or the room any free-standing object needs), from the registry.
    double rad(const char* id) { return content->objects[static_cast<std::size_t>(type(id))].radius_dm / 10.0; }
    const char* hedge() { return rng.below(3) == 0 ? "hedge_8m_b" : "hedge_8m_a"; }

    void ground(int x0, int y0, int x1, int y1, Ground g, int var = 0) {
        run(cmd::set_ground(std::clamp(x0, 0, kW - 1), std::clamp(y0, 0, kH - 1), std::clamp(x1, 0, kW - 1), std::clamp(y1, 0, kH - 1), static_cast<i32>(g), var), "ground");
    }
    Ground ground_at(int x, int y) const { return static_cast<Ground>(w.map.tile(x, y).ground); }
    bool soft(int x, int y) const { // open land: nothing built, not water, not a road
        if (!w.map.has_tile(x, y)) return false;
        const Tile& t = w.map.tile(x, y);
        if (t.track != 0 || t.station != 0 || t.bridge != 0 || (t.flags & kTileBlocked) != 0) return false;
        const Ground g = static_cast<Ground>(t.ground);
        return g != Ground::Water && g != Ground::RoadCobble && g != Ground::LaneDirt && g != Ground::Paving && g != Ground::Gravel;
    }

    // A building by the tile of its south-west corner.
    bool building(const char* id, int tx, int ty, int rot) {
        const ObjectType& t = content->objects[static_cast<std::size_t>(type(id))];
        const int fw = (rot & 1) != 0 ? t.fp_h : t.fp_w;
        const int fh = (rot & 1) != 0 ? t.fp_w : t.fp_h;
        const CmdResult r = run(cmd::place_object(type(id), tx * kTileMm + fw * kHalfTileMm, ty * kTileMm + fh * kHalfTileMm, rot, static_cast<i32>(variant())), id);
        if (r.ok()) ++counts[id];
        return r.ok();
    }

    double tdist(double x, double y) const {
        const int ix = static_cast<int>(x);
        const int iy = static_cast<int>(y);
        if (ix < 0 || iy < 0 || ix >= kW * 8 || iy >= kH * 8) return 99.0;
        return track_dist[static_cast<std::size_t>(iy) * (kW * 8) + static_cast<std::size_t>(ix)];
    }

    static bool is_road(Ground gr) { return gr == Ground::RoadCobble || gr == Ground::LaneDirt; }
    static bool is_hard(Ground gr) { return gr == Ground::RoadCobble || gr == Ground::LaneDirt || gr == Ground::Paving || gr == Ground::Gravel; }

    // Distance from a point to the nearest road surface, yard, building or water (metres).
    // Roads and lanes are ribbons through the middle of their tiles; `water` picks water instead.
    double hard_dist(double x, double y, bool water) const {
        const int tx = static_cast<int>(x / 8);
        const int ty = static_cast<int>(y / 8);
        double best = 99.0;
        for (int ny = ty - 2; ny <= ty + 2; ++ny) {
            for (int nx = tx - 2; nx <= tx + 2; ++nx) {
                if (!w.map.has_tile(nx, ny)) continue;
                const Tile& o = w.map.tile(nx, ny);
                const Ground gr = static_cast<Ground>(o.ground);
                const double dx = std::max({nx * 8.0 - x, 0.0, x - (nx + 1) * 8.0});
                const double dy = std::max({ny * 8.0 - y, 0.0, y - (ny + 1) * 8.0});
                if (water) {
                    if (gr == Ground::Water) best = std::min(best, std::hypot(dx, dy));
                    continue;
                }
                if ((o.flags & kTileBlocked) != 0 || gr == Ground::Paving || gr == Ground::Gravel) {
                    best = std::min(best, std::hypot(dx, dy));
                } else if (is_road(gr)) {
                    const double half = gr == Ground::RoadCobble ? 2.7 : 1.8;
                    const double lx = x - (nx + 0.5) * 8.0;
                    const double ly = y - (ny + 0.5) * 8.0;
                    double d = std::hypot(lx, ly);
                    for (int e = 0; e < 4; ++e) {
                        const int ax = nx + kEdgeDx[e];
                        const int ay = ny + kEdgeDy[e];
                        if (w.map.has_tile(ax, ay) && !is_hard(static_cast<Ground>(w.map.tile(ax, ay).ground))) continue;
                        const double along = std::clamp(lx * kEdgeDx[e] + ly * kEdgeDy[e], 0.0, 4.0);
                        d = std::min(d, std::hypot(lx - along * kEdgeDx[e], ly - along * kEdgeDy[e]));
                    }
                    best = std::min(best, std::max(0.0, d - half));
                }
            }
        }
        return best;
    }

    // Distance from a point to the nearest tile a building stands on (metres).
    double built_dist(double x, double y) const {
        const int tx = static_cast<int>(x / 8);
        const int ty = static_cast<int>(y / 8);
        double best = 99.0;
        for (int ny = ty - 2; ny <= ty + 2; ++ny)
            for (int nx = tx - 2; nx <= tx + 2; ++nx) {
                if (!w.map.has_tile(nx, ny) || (w.map.tile(nx, ny).flags & kTileBlocked) == 0) continue;
                // Buildings stand about a metre inside their plot.
                const double dx = std::max({nx * 8.0 + 0.9 - x, 0.0, x - (nx + 1) * 8.0 + 0.9});
                const double dy = std::max({ny * 8.0 + 0.9 - y, 0.0, y - (ny + 1) * 8.0 + 0.9});
                best = std::min(best, std::hypot(dx, dy));
            }
        return best;
    }

    bool room(double x, double y, double r, double overlap) const {
        const int tx = static_cast<int>(x / 8);
        const int ty = static_cast<int>(y / 8);
        for (int ny = std::max(0, ty - 2); ny <= std::min(kH - 1, ty + 2); ++ny)
            for (int nx = std::max(0, tx - 2); nx <= std::min(kW - 1, tx + 2); ++nx)
                for (std::size_t k = 0; k < placed[nx][ny].size(); ++k) {
                    if (r > 2.5 && radii[nx][ny][k] < 1.0) continue; // a tree's crown hangs over reeds, a hedge, a bench
                    if (std::hypot(placed[nx][ny][k].first - x, placed[nx][ny][k].second - y) < (r + radii[nx][ny][k]) * overlap) return false;
                }
        return true;
    }

    bool place(const char* id, double x, double y, double r, int rot) {
        const int rr = rot >= 0 ? rot : static_cast<int>(rng.below(4));
        const CmdResult res = w.execute(cmd::place_object(type(id), static_cast<i32>(std::lround(x * 1000)), static_cast<i32>(std::lround(y * 1000)), rr, static_cast<i32>(variant())));
        if (!res.ok()) return false;
        const int tx = static_cast<int>(x / 8);
        const int ty = static_cast<int>(y / 8);
        placed[tx][ty].push_back({x, y});
        radii[tx][ty].push_back(r);
        ++counts[id];
        return true;
    }

    // Something that grows or stands on open land (a tree, a bush, an animal): it keeps
    // clear of the track, of roads, yards and buildings, of water and of what is there
    // already. `overlap` below 1 lets crowns in a wood interlock.
    bool thing(const char* id, double x, double y, double r, int rot = -1, double overlap = 1.0, double track_clear = 3.6) {
        if (x < 1.0 || y < 1.0 || x > kW * 8 - 1.0 || y > kH * 8 - 1.0) return false;
        const Tile& t = w.map.tile(static_cast<int>(x / 8), static_cast<int>(y / 8));
        if (static_cast<Ground>(t.ground) == Ground::Water || (t.flags & kTileBlocked) != 0) return false;
        // Nothing grows on the weir: its two end pieces reach 4 m up the pond and 14 m down the
        // pool, and the engine lowers the bed under them.
        if (x > (kWeirX - 0.6) * 8.0 && x < (kWeirX + 1.9) * 8.0 && y > 263.0 && y < 313.0) return false;
        if (tdist(x, y) < r * 0.8 + track_clear) return false;
        if (hard_dist(x, y, false) < r * 0.75 + 0.4) return false;
        if (built_dist(x, y) < rad(id) + 0.5) return false; // no crown over a roof
        if (hard_dist(x, y, true) < std::min(r * 0.4, 1.6)) return false;
        if (!room(x, y, r, overlap)) return false;
        return place(id, x, y, r, rot);
    }
    // Something on the water (reeds, a boat, a duck, the weir).
    bool afloat(const char* id, double x, double y, double r, int rot = -1) {
        if (x < 1.0 || y < 1.0 || x > kW * 8 - 1.0 || y > kH * 8 - 1.0) return false;
        if (static_cast<Ground>(w.map.tile(static_cast<int>(x / 8), static_cast<int>(y / 8)).ground) != Ground::Water) return false;
        if (!room(x, y, r, 1.0)) return false;
        return place(id, x, y, r, rot);
    }
    // Something put exactly where it is wanted (station furniture, market stalls).
    void put(const char* id, double x, double y, int rot, double r = 0.4) {
        if (!place(id, x, y, r, rot)) {
            std::fprintf(stderr, "mapgen: could not put %s at %.1f, %.1f\n", id, x, y);
            ++failures;
        }
    }

    // ---- Boundaries --------------------------------------------------------------------------
    // Hedges, fences and walls are first asked for on tile edges, because that is where one
    // kind of ground meets another. They are then laid as real lines (lay_boundaries): the
    // edges are joined into runs, a stair-step becomes one straight slant, corners are cut,
    // long runs wander a little, and 8 m lengths are set end to end along the result. So a
    // boundary follows the ground to within a couple of metres but never follows the grid.
    struct Wanted {
        const char* id;
        int owner; // the enclosed parcel this is the ring fence of, or 0: such a boundary runs on
                   // through the places where other hedges meet it
    };
    std::map<std::pair<int, int>, Wanted> bedge; // wanted, by edge midpoint in half tiles (one of them odd)
    struct HedgePt {
        double x, y, ux, uy;
    };
    std::vector<HedgePt> hedge_pts;                     // every length of hedge laid: trees grow in hedges
    double stray_max = 0.0;                             // how far a laid length is from the tile edges it stands for
    double stray_sum = 0.0;
    int stray_n = 0;
    std::vector<std::pair<double, double>> field_nodes; // where three or more boundaries meet: field corners

    void want_edge(const char* id, int hx, int hy, int owner = 0) {
        if (id == nullptr || bedge.count({hx, hy}) != 0) return;
        const bool along_x = (hx & 1) != 0;
        const int tx = along_x ? (hx - 1) / 2 : hx / 2;
        const int ty = along_x ? hy / 2 : (hy - 1) / 2;
        const int ax = along_x ? tx : tx - 1;
        const int ay = along_x ? ty - 1 : ty;
        if (!w.map.has_tile(ax, ay) || !w.map.has_tile(tx, ty)) return;
        int hard = 0;
        for (const auto& t2 : {std::pair<int, int>{ax, ay}, {tx, ty}}) {
            const Tile& t = w.map.tile(t2.first, t2.second);
            if (t.track != 0 || t.station != 0 || (t.flags & kTileBlocked) != 0 || static_cast<Ground>(t.ground) == Ground::Water) return;
            if (is_hard(static_cast<Ground>(t.ground))) ++hard;
        }
        if (hard == 2 || tdist(hx * 4.0, hy * 4.0) < 5.5) return; // a road may run along one side, not both
        bedge[{hx, hy}] = Wanted{id, owner};
    }
    void want_rect(const char* id, int x0, int y0, int x1, int y1) { // round a block of tiles
        for (int x = x0; x <= x1; ++x) {
            want_edge(id, x * 2 + 1, y0 * 2);
            want_edge(id, x * 2 + 1, (y1 + 1) * 2);
        }
        for (int y = y0; y <= y1; ++y) {
            want_edge(id, x0 * 2, y * 2 + 1);
            want_edge(id, (x1 + 1) * 2, y * 2 + 1);
        }
    }
    // How far a boundary may wander from its tile edge here: nothing next to roads, yards and houses.
    double wander(double x, double y) const { return hard_dist(x, y, false) > 6.0 && hard_dist(x, y, true) > 4.0 ? 1.5 : 0.0; }
    void lay_boundaries() {
        struct E {
            int hx, hy;
            const char* id;
            int owner;
            int c0, c1; // the corners at its two ends (cy * 128 + cx)
            bool used;
        };
        std::vector<E> es;
        std::map<int, std::vector<int>> at;
        for (const auto& kv : bedge) {
            const int hx = kv.first.first;
            const int hy = kv.first.second;
            const bool along_x = (hx & 1) != 0;
            const int c0 = along_x ? (hy / 2) * 128 + (hx - 1) / 2 : ((hy - 1) / 2) * 128 + hx / 2;
            const int c1 = along_x ? c0 + 1 : c0 + 128;
            at[c0].push_back(static_cast<int>(es.size()));
            at[c1].push_back(static_cast<int>(es.size()));
            es.push_back({hx, hy, kv.second.id, kv.second.owner, c0, c1, false});
        }
        for (const auto& kv : at)
            if (kv.second.size() >= 3) field_nodes.push_back({(kv.first % 128) * 8.0, (kv.first / 128) * 8.0});
        // The one other edge of the same kind at this corner, or -1 (the run ends at a junction).
        const auto next = [&](int e, int corner) {
            int found = -1;
            int n = 0;
            for (const int k : at[corner])
                if (k != e && es[static_cast<std::size_t>(k)].owner == es[static_cast<std::size_t>(e)].owner && std::strcmp(es[static_cast<std::size_t>(k)].id, es[static_cast<std::size_t>(e)].id) == 0) {
                    found = k;
                    ++n;
                }
            return n == 1 ? found : -1;
        };
        struct P {
            double x, y;
        };
        for (std::size_t first = 0; first < es.size(); ++first) {
            if (es[first].used) continue;
            es[first].used = true;
            // Walk the run both ways from this edge; `corners` are the tile corners it passes.
            std::vector<int> corners = {es[first].c0, es[first].c1};
            bool closed = false;
            for (int cur = static_cast<int>(first);;) {
                const int nx = next(cur, corners.back());
                if (nx == static_cast<int>(first)) closed = true;
                if (nx < 0 || es[static_cast<std::size_t>(nx)].used) break;
                es[static_cast<std::size_t>(nx)].used = true;
                corners.push_back(es[static_cast<std::size_t>(nx)].c0 == corners.back() ? es[static_cast<std::size_t>(nx)].c1 : es[static_cast<std::size_t>(nx)].c0);
                cur = nx;
            }
            if (!closed) {
                for (int cur = static_cast<int>(first);;) {
                    const int nx = next(cur, corners.front());
                    if (nx < 0 || es[static_cast<std::size_t>(nx)].used) break;
                    es[static_cast<std::size_t>(nx)].used = true;
                    corners.insert(corners.begin(), es[static_cast<std::size_t>(nx)].c0 == corners.front() ? es[static_cast<std::size_t>(nx)].c1 : es[static_cast<std::size_t>(nx)].c0);
                    cur = nx;
                }
            }
            const auto cpt = [](int c) { return P{(c % 128) * 8.0, (c / 128) * 8.0}; };
            // One point on every edge. In a stair-step (each edge turns from the last) it is the
            // middle: those lie on one straight slant. At the end of a straight run it is 2 m
            // short of the turn, so a corner is cut by a metre and a half and no more.
            const std::size_t edges = corners.size() - 1;
            const auto along_x = [&](std::size_t i) { return corners[i] / 128 == corners[i + 1] / 128; };
            const auto turns = [&](std::size_t i, std::size_t j) { return along_x(i) != along_x(j); }; // does the run turn between edges i and j
            std::vector<P> raw;
            if (!closed) raw.push_back(cpt(corners.front()));
            for (std::size_t i = 0; i < edges; ++i) {
                const bool before = i > 0 ? turns(i - 1, i) : (closed && turns(edges - 1, 0));
                const bool after = i + 1 < edges ? turns(i, i + 1) : (closed && turns(edges - 1, 0));
                const double where = before == after ? 0.5 : (after ? 0.75 : 0.25);
                const P a = cpt(corners[i]);
                const P b = cpt(corners[i + 1]);
                raw.push_back({a.x + (b.x - a.x) * where, a.y + (b.y - a.y) * where});
            }
            raw.push_back(closed ? raw.front() : cpt(corners.back()));
            // Straighten: drop every point that lies on the line through its neighbours that stay.
            std::vector<char> keep(raw.size(), 0);
            keep.front() = keep.back() = 1;
            if (closed) keep[raw.size() / 2] = 1;
            std::vector<std::pair<std::size_t, std::size_t>> todo;
            if (closed) {
                todo.push_back({0, raw.size() / 2});
                todo.push_back({raw.size() / 2, raw.size() - 1});
            } else {
                todo.push_back({0, raw.size() - 1});
            }
            while (!todo.empty()) {
                const std::pair<std::size_t, std::size_t> seg = todo.back();
                todo.pop_back();
                const double dx = raw[seg.second].x - raw[seg.first].x;
                const double dy = raw[seg.second].y - raw[seg.first].y;
                const double len = std::hypot(dx, dy);
                double far = 0.35;
                std::size_t far_i = 0;
                for (std::size_t i = seg.first + 1; i < seg.second; ++i) {
                    const double d = len < 1e-9 ? std::hypot(raw[i].x - raw[seg.first].x, raw[i].y - raw[seg.first].y) : std::fabs((raw[i].x - raw[seg.first].x) * dy - (raw[i].y - raw[seg.first].y) * dx) / len;
                    if (d > far) {
                        far = d;
                        far_i = i;
                    }
                }
                if (far_i != 0) {
                    keep[far_i] = 1;
                    todo.push_back({seg.first, far_i});
                    todo.push_back({far_i, seg.second});
                }
            }
            // Long straights get a point every 12 m or so, and every point wanders a little.
            std::vector<P> line;
            P prev{};
            bool have = false;
            for (std::size_t i = 0; i < raw.size(); ++i) {
                if (keep[i] == 0) continue;
                if (have) {
                    const double len = std::hypot(raw[i].x - prev.x, raw[i].y - prev.y);
                    const int parts = std::max(1, static_cast<int>(std::lround(len / 12.0)));
                    for (int k = 1; k < parts; ++k) line.push_back({prev.x + (raw[i].x - prev.x) * k / parts, prev.y + (raw[i].y - prev.y) * k / parts});
                }
                line.push_back(raw[i]);
                prev = raw[i];
                have = true;
            }
            // (Only along runs that follow a tile edge: on a slant the stair corners of the ground
            // already reach 2.8 m across the line, and that is as far as a field may cross its hedge.)
            {
                std::vector<char> straight(line.size(), 1);
                for (std::size_t i = 0; i + 1 < line.size(); ++i)
                    if (std::fabs(line[i + 1].x - line[i].x) > 0.01 && std::fabs(line[i + 1].y - line[i].y) > 0.01) straight[i] = straight[i + 1] = 0;
                for (std::size_t i = 0; i < line.size(); ++i) {
                    if (straight[i] == 0) continue;
                    P& q = line[i];
                    const double amp = 2.0 * wander(q.x, q.y);
                    const double ox = amp * fbm(q.x / 31.0, q.y / 31.0, 201);
                    const double oy = amp * fbm(q.x / 31.0, q.y / 31.0, 202);
                    q.x += ox;
                    q.y += oy;
                }
            }
            // Set the lengths end to end along it.
            std::vector<double> run(line.size(), 0.0);
            for (std::size_t i = 1; i < line.size(); ++i) run[i] = run[i - 1] + std::hypot(line[i].x - line[i - 1].x, line[i].y - line[i - 1].y);
            const double total = run.back();
            if (total < 3.0) continue;
            const auto point_at = [&](double d) {
                std::size_t i = 1;
                while (i + 1 < line.size() && run[i] < d) ++i;
                const double span = run[i] - run[i - 1];
                const double t = span < 1e-9 ? 0.0 : (d - run[i - 1]) / span;
                return P{line[i - 1].x + (line[i].x - line[i - 1].x) * t, line[i - 1].y + (line[i].y - line[i - 1].y) * t};
            };
            const int pieces = std::max(1, static_cast<int>(std::ceil(total / 7.9)));
            const char* kind = es[first].id;
            const bool hedge_kind = std::strncmp(kind, "hedge", 5) == 0;
            for (int k = 0; k < pieces; ++k) {
                const P a = point_at(total * k / pieces);
                const P b = point_at(total * (k + 1) / pieces);
                const double mx = (a.x + b.x) / 2;
                const double my = (a.y + b.y) / 2;
                if (mx < 0.5 || my < 0.5 || mx > kW * 8 - 0.5 || my > kH * 8 - 0.5) continue;
                const Tile& t = w.map.tile(static_cast<int>(mx / 8), static_cast<int>(my / 8));
                if (static_cast<Ground>(t.ground) == Ground::Water || (t.flags & kTileBlocked) != 0 || tdist(mx, my) < 4.6 || hard_dist(mx, my, false) < 0.45) continue;
                const double pick = hash01(static_cast<int>(mx * 3), static_cast<int>(my * 3), 78);
                const char* id = kind;
                if (pick < 0.06) continue; // a gap: the hedge has died here, or a cart goes through
                if (pick < 0.105 && hedge_kind) id = "hedge_gap_8m";                                        // a field gate in the hedge
                else if (pick < 0.10 && std::strcmp(kind, "prop_village_wall_stone_8m") == 0) id = "prop_village_gate"; // or in the wall
                sync(60, static_cast<int>(std::lround(mx * 100)), static_cast<int>(std::lround(my * 100))); // each length keeps its flip and its variant
                const double ang = std::atan2(b.y - a.y, b.x - a.x) * 180.0 / 3.14159265358979 + (rng.below(2) != 0 ? 180.0 : 0.0);
                if (!place_yaw(id, mx, my, ang, 0.0)) continue; // rotation 0: it runs east-west
                const double len = std::max(1e-9, std::hypot(b.x - a.x, b.y - a.y));
                if (hedge_kind) hedge_pts.push_back({mx, my, (b.x - a.x) / len, (b.y - a.y) / len});
                // How far this length strays from the edges that were asked for (its middle and both ends).
                for (const P& q : {a, P{mx, my}, b}) {
                    double best = 99.0;
                    const int qx = static_cast<int>(std::lround(q.x / 4.0));
                    const int qy = static_cast<int>(std::lround(q.y / 4.0));
                    for (int ey = qy - 4; ey <= qy + 4; ++ey)
                        for (int ex = qx - 4; ex <= qx + 4; ++ex) {
                            if (((ex ^ ey) & 1) == 0 || bedge.count({ex, ey}) == 0) continue;
                            const bool ax = (ex & 1) != 0; // the edge runs along x
                            const double dx = ax ? std::max(0.0, std::fabs(q.x - ex * 4.0) - 4.0) : q.x - ex * 4.0;
                            const double dy = ax ? q.y - ey * 4.0 : std::max(0.0, std::fabs(q.y - ey * 4.0) - 4.0);
                            best = std::min(best, std::hypot(dx, dy));
                        }
                    stray_max = std::max(stray_max, best);
                    stray_sum += best;
                    ++stray_n;
                }
            }
        }
    }

    // ---- Stones ------------------------------------------------------------------------
    // Three sizes, three stones of each: low flat stones one could step on (rock_a, _a2; _a3 is
    // rounder), boulders (rock_b*), great boulders and a low outcrop (rock_c*). A stone lies
    // where stones lie: on rough ground or a gravel bar, or in a field's corner against the
    // hedge where it was dragged; never in hay, in a crop, on a verge or in the water. No two
    // neighbours of a size are the same stone.
    struct Stone {
        double x, y;
        int size, kind;
    };
    struct Seg {
        double ax, ay, bx, by;
    };
    std::vector<Stone> stones;
    std::vector<Seg> fences; // every length of hedge, fence and wall, as laid
    bool ghost = false;
    std::vector<std::pair<double, double>> ghosts; // where each ghost stands, in order
    // Take back the ghosts laid since there were `keep` of them (a trial run).
    void lay_ghosts(std::size_t keep) {
        while (ghosts.size() > keep) {
            const int tx = std::clamp(static_cast<int>(ghosts.back().first / 8), 0, kW - 1);
            const int ty = std::clamp(static_cast<int>(ghosts.back().second / 8), 0, kH - 1);
            placed[tx][ty].pop_back();
            radii[tx][ty].pop_back();
            ghosts.pop_back();
        }
    }
    // Shade a flock lies up in: the side of a tree's trunk, a wall or a hedge that the afternoon
    // sun (in the west-north-west) does not reach.
    std::vector<std::pair<double, double>> shade;
    struct LieUp {
        double x, y;
        int parcel, n;
    };
    std::vector<LieUp> lie_ups; // where some of a flock lie down: laid in section 13c
    void build_shade() {
        if (!shade.empty()) return;
        build_fences();
        const double sunx = 0.924; // the way the light travels
        const double suny = -0.383;
        for (u32 i = 0; i < w.map.objects.slot_count(); ++i) {
            if (!w.map.objects.alive_at(i)) continue;
            const MapObject& o = w.map.objects.at(i);
            const ObjectType& type = content->objects[o.type];
            if (type.id.rfind("tree_", 0) == 0 && type.radius_dm >= 25) shade.push_back({o.x_mm / 1000.0 + 3.2 * sunx, o.y_mm / 1000.0 + 3.2 * suny}); // under the crown, on the trunk's shaded side
        }
        for (const Seg& s : fences) {
            const double len = std::max(1e-9, std::hypot(s.bx - s.ax, s.by - s.ay));
            const double nx = -(s.by - s.ay) / len;
            const double ny = (s.bx - s.ax) / len;
            const double lit = nx * sunx + ny * suny;
            if (std::fabs(lit) < 0.45) continue; // the sun shines along it: no shade to speak of
            for (const double along : {0.25, 0.5, 0.75}) shade.push_back({s.ax + (s.bx - s.ax) * along + nx * (lit > 0 ? 1.3 : -1.3), s.ay + (s.by - s.ay) * along + ny * (lit > 0 ? 1.3 : -1.3)});
        }
    }
    static double stone_r(int size) { return size == 0 ? 0.65 : (size == 1 ? 1.25 : 1.95); }
    static double seg_dist(const Seg& s, double x, double y) {
        const double dx = s.bx - s.ax;
        const double dy = s.by - s.ay;
        const double u = std::clamp(((x - s.ax) * dx + (y - s.ay) * dy) / std::max(1e-9, dx * dx + dy * dy), 0.0, 1.0);
        return std::hypot(x - (s.ax + dx * u), y - (s.ay + dy * u));
    }
    double fence_dist(double x, double y) const {
        double best = 99.0;
        for (const Seg& s : fences) best = std::min(best, seg_dist(s, x, y));
        return best;
    }
    static bool rough(Ground gr) { return gr == Ground::Grass || gr == Ground::Pasture || gr == Ground::ForestFloor || gr == Ground::Rock || gr == Ground::Sand; }
    static bool tilled(Ground gr) { return gr == Ground::FieldCereal || gr == Ground::FieldRapeseed || gr == Ground::FieldRoots || gr == Ground::FieldPloughed || gr == Ground::Meadow; }
    // Which of the three stones of a size: not the one a neighbour within 14 m already is.
    int stone_kind(int size, double x, double y) {
        int kind = static_cast<int>(rng.below(3));
        for (int tries = 0; tries < 3; ++tries, kind = (kind + 1) % 3) {
            bool taken = false;
            for (const Stone& s : stones) taken = taken || (s.size == size && s.kind == kind && std::hypot(s.x - x, s.y - y) < 14.0);
            if (!taken) break;
        }
        return kind;
    }
    static const char* stone_id(int size, int kind) {
        static const char* const k[3][3] = {{"rock_a", "rock_a2", "rock_a3"}, {"rock_b", "rock_b2", "rock_b3"}, {"rock_c", "rock_c2", "rock_c3"}};
        return k[size][kind];
    }
    void build_fences() {
        if (!fences.empty()) return;
        for (u32 i = 0; i < w.map.objects.slot_count(); ++i) {
            if (!w.map.objects.alive_at(i)) continue;
            const MapObject& o = w.map.objects.at(i);
            if ((content->objects[o.type].flags & kObjEdge) == 0) continue;
            const double a = ((o.rot & 3) * 90.0 + o.fine * (90.0 / 64.0)) * 3.14159265358979 / 180.0; // rotation 0: it runs east-west
            fences.push_back({o.x_mm / 1000.0 - 4.0 * std::cos(a), o.y_mm / 1000.0 - 4.0 * std::sin(a), o.x_mm / 1000.0 + 4.0 * std::cos(a), o.y_mm / 1000.0 + 4.0 * std::sin(a)});
        }
    }
    // Room for something of radius r that stands or lies on the ground: clear of every trunk
    // (a crown is no obstacle), figure, prop and stone, and of every hedge and wall.
    bool free_at(double x, double y, double r) const {
        if (x < 1.0 || y < 1.0 || x > kW * 8 - 1.0 || y > kH * 8 - 1.0) return false;
        const int tx = static_cast<int>(x / 8);
        const int ty = static_cast<int>(y / 8);
        if ((w.map.tile(tx, ty).flags & kTileBlocked) != 0 || w.map.tile(tx, ty).track != 0) return false;
        if (fence_dist(x, y) < r + 0.5) return false;
        for (int ny = std::max(0, ty - 1); ny <= std::min(kH - 1, ty + 1); ++ny)
            for (int nx = std::max(0, tx - 1); nx <= std::min(kW - 1, tx + 1); ++nx)
                for (std::size_t n = 0; n < placed[nx][ny].size(); ++n)
                    if (std::hypot(placed[nx][ny][n].first - x, placed[nx][ny][n].second - y) < r + (radii[nx][ny][n] > 2.0 ? 0.6 : std::min(radii[nx][ny][n], 0.8))) return false;
        return true;
    }
    // An angler. His float rides on the water about 3 m in front of him, and that water lies
    // water_below_m (0.30 m: his sidecar) under his feet. So he stands on the bank's own slope,
    // which on this map is the dry margin of a water tile: at the nearest spot to (x, y) where
    // the ground is 0.27 to 0.33 m above that water, turned to where it is deepest 3 m ahead
    // (0.2 m or more), with the water's edge within 2.5 m of his feet.
    void angler(const present::Terrain& land, double x, double y) {
        double best = 1e9;
        double bx = 0.0;
        double by = 0.0;
        double byaw = 0.0;
        for (double py = y - 14.0; py <= y + 14.0; py += 0.25)
            for (double px = x - 14.0; px <= x + 14.0; px += 0.25) {
                const double d = std::hypot(px - x, py - y);
                if (d >= best || px < 4.0 || py < 4.0 || px > kW * 8 - 4.0 || py > kH * 8 - 4.0) continue;
                const Tile& own = w.map.tile(static_cast<int>(px / 8), static_cast<int>(py / 8));
                if (static_cast<Ground>(own.ground) != Ground::Water) continue;
                const double level = own.water_level;
                const double above = land.height(px, py) - level;
                if (above < 0.27 || above > 0.33 || tdist(px, py) < 5.0 || !free_at(px, py, 0.5)) continue;
                double deepest = 0.2;
                double yaw = -1.0;
                for (int k = 0; k < 24; ++k) {
                    const double a = k * 15.0 * 3.14159265358979 / 180.0;
                    const double fx = std::sin(a); // yaw 0 faces south, and turns counter-clockwise
                    const double fy = -std::cos(a);
                    const Tile& out = w.map.tile(static_cast<int>((px + 3.0 * fx) / 8), static_cast<int>((py + 3.0 * fy) / 8));
                    if (static_cast<Ground>(out.ground) != Ground::Water || out.water_level != own.water_level) continue;
                    if (land.height(px + 2.5 * fx, py + 2.5 * fy) > level - 0.02) continue;
                    const double depth = level - land.height(px + 3.0 * fx, py + 3.0 * fy);
                    if (depth > deepest) {
                        deepest = depth;
                        yaw = k * 15.0;
                    }
                }
                if (yaw < 0.0) continue;
                best = d;
                bx = px;
                by = py;
                byaw = yaw;
            }
        if (best > 1e8 || !place_yaw("person_angler_a", bx, by, byaw, 0.5)) {
            std::fprintf(stderr, "mapgen: no bank for an angler near %.0f, %.0f\n", x, y);
            ++failures;
        }
    }
    // Is this a place for a stone of this size? corner: in a field's corner, against its hedge.
    bool stone_fits(int size, double x, double y, bool corner) const {
        const double R = stone_r(size);
        if (x < R + 1.0 || y < R + 1.0 || x > kW * 8 - R - 1.0 || y > kH * 8 - R - 1.0) return false;
        for (const double ox : {-R, 0.0, R})
            for (const double oy : {-R, 0.0, R}) { // all of it on ground a stone lies on
                const Tile& tl = w.map.tile(static_cast<int>((x + ox) / 8), static_cast<int>((y + oy) / 8));
                const Ground gr = static_cast<Ground>(tl.ground);
                if (gr == Ground::Water || (tl.flags & kTileBlocked) != 0 || tl.track != 0) return false;
                if (!(rough(gr) || (corner && tilled(gr)))) return false;
            }
        if (tdist(x, y) < R + 3.5 || hard_dist(x, y, false) < R + (corner ? 3.0 : 5.0)) return false;
        const double fd = fence_dist(x, y);
        if (fd < R + 0.7 || (corner && fd > R + 2.2)) return false;
        for (const Stone& s : stones)
            if (std::hypot(s.x - x, s.y - y) < R + stone_r(s.size) + 0.15) return false;
        const int tx = static_cast<int>(x / 8);
        const int ty = static_cast<int>(y / 8);
        for (int ny = std::max(0, ty - 1); ny <= std::min(kH - 1, ty + 1); ++ny)
            for (int nx = std::max(0, tx - 1); nx <= std::min(kW - 1, tx + 1); ++nx)
                for (std::size_t n = 0; n < placed[nx][ny].size(); ++n) // (a tree is its trunk; a ghost of the first set is nothing)
                    if (std::hypot(placed[nx][ny][n].first - x, placed[nx][ny][n].second - y) < R + (radii[nx][ny][n] > 2.0 ? 0.6 : radii[nx][ny][n]) + 0.2) return false;
        return true;
    }
    // A stone at this spot, or at the nearest place for one within reach. kind -1: pick.
    bool stone(int size, double x, double y, double reach = 4.0, bool corner = false, int kind = -1) {
        for (double d = 0.0; d <= reach; d += 0.5)
            for (int k = 0; k < (d > 0.0 ? 12 : 1); ++k) {
                const double px = x + d * std::cos(k * 0.5236 + d);
                const double py = y + d * std::sin(k * 0.5236 + d);
                if (reach > 0.0 && !stone_fits(size, px, py, corner)) continue;
                const int which = kind >= 0 ? kind : stone_kind(size, px, py);
                if (!place_yaw(stone_id(size, which), px, py, any_yaw(), stone_r(size))) continue;
                stones.push_back({px, py, size, which});
                return true;
            }
        return false;
    }

    // ---- Free placement with a free rotation -----------------------------------------
    // yaw: degrees counter-clockwise seen from above; at 0 the asset's front faces south.
    bool place_yaw(const char* id, double x, double y, double yaw, double r) {
        double a = std::fmod(yaw, 360.0);
        if (a < 0) a += 360.0;
        const int steps = static_cast<int>(std::lround(a * 64.0 / 90.0)) & 255;
        if (ghost) { // draws what it drew and keeps its room, but nothing is put there
            (void)variant();
            placed[std::clamp(static_cast<int>(x / 8), 0, kW - 1)][std::clamp(static_cast<int>(y / 8), 0, kH - 1)].push_back({x, y});
            radii[std::clamp(static_cast<int>(x / 8), 0, kW - 1)][std::clamp(static_cast<int>(y / 8), 0, kH - 1)].push_back(r);
            ghosts.push_back({x, y});
            return true;
        }
        const CmdResult res = w.execute(cmd::place_object(type(id), static_cast<i32>(std::lround(x * 1000)), static_cast<i32>(std::lround(y * 1000)), steps >> 6, static_cast<i32>(variant()), steps & 63));
        if (!res.ok()) return false;
        const int tx = std::clamp(static_cast<int>(x / 8), 0, kW - 1);
        const int ty = std::clamp(static_cast<int>(y / 8), 0, kH - 1);
        placed[tx][ty].push_back({x, y});
        radii[tx][ty].push_back(r);
        ++counts[id];
        return true;
    }
    // Put exactly here, facing this way; it is a mistake in the generator if it cannot be.
    void set(const char* id, double x, double y, double yaw, double r = 0.35) {
        if (!place_yaw(id, x, y, yaw, r)) {
            std::fprintf(stderr, "mapgen: could not set %s at %.1f, %.1f\n", id, x, y);
            ++failures;
        }
    }
    // The same, but only on open land clear of the track (for things scattered by rule).
    bool strew(const char* id, double x, double y, double yaw, double r, double track_clear = 3.2, double overlap = 1.0) {
        if (x < 1.0 || y < 1.0 || x > kW * 8 - 1.0 || y > kH * 8 - 1.0) return false;
        const Tile& t = w.map.tile(static_cast<int>(x / 8), static_cast<int>(y / 8));
        if (static_cast<Ground>(t.ground) == Ground::Water || (t.flags & kTileBlocked) != 0) return false;
        if (tdist(x, y) < track_clear || !room(x, y, r, overlap)) return false;
        return place_yaw(id, x, y, yaw, r);
    }
    // Someone at the water's edge: on the nearest dry spot to (x, y), facing the water.
    void ashore(const char* id, double x, double y) {
        for (double r = 0.0; r < 14.0; r += 0.5)
            for (int k = 0; k < 16; ++k) {
                const double px = x + r * std::cos(k * 0.3927);
                const double py = y + r * std::sin(k * 0.3927);
                if (px < 1 || py < 1 || px > kW * 8 - 1 || py > kH * 8 - 1) continue;
                if (hard_dist(px, py, true) < 0.5 || !room(px, py, 0.4, 1.0)) continue;
                if (place_yaw(id, px, py, r > 0 ? std::atan2(x - px, -(y - py)) * 180.0 / 3.14159265358979 : any_yaw(), 0.4)) return;
            }
        std::fprintf(stderr, "mapgen: no dry ground for %s near %.1f, %.1f\n", id, x, y);
        ++failures;
    }
    double any_yaw() { return rng.below(360); }
    // A point given in an object's own frame (x to its right... front is -y), in the world.
    static void local(double ox, double oy, double yaw, double lx, double ly, double& wx, double& wy) {
        const double a = yaw * 3.14159265358979 / 180.0;
        wx = ox + lx * std::cos(a) - ly * std::sin(a);
        wy = oy + lx * std::sin(a) + ly * std::cos(a);
    }
    int cases = 0; // travellers placed so far: a man with a suitcase, a woman with a bag, in turn
    const char* someone() {
        static const char* const k[] = {"person_man_a", "person_man_b", "person_man_c", "person_woman_a", "person_woman_b", "person_woman_c"};
        return k[rng.below(6)];
    }
    // A knot of people standing about, mostly turned towards (fx, fy).
    // luggage: every so-manyth of them is a traveller with a case or a bag (the same draws: only the figure differs).
    // luggage -1: working men only (a yard, a quay): a woman drawn becomes a man in a cap.
    void people(double cx, double cy, double sx, double sy, int n, double fx, double fy, bool children = false, int luggage = 0) {
        for (int tries = 0, made = 0; tries < n * 30 && made < n; ++tries) {
            const double x = cx + (rng.below(2001) / 1000.0 - 1.0) * sx;
            const double y = cy + (rng.below(2001) / 1000.0 - 1.0) * sy;
            if (!room(x, y, 0.45, 1.0)) continue;
            // Facing: yaw 0 looks south; towards (dx, dy) is atan2(dx, -dy).
            const double face = std::atan2(fx - x, -(fy - y)) * 180.0 / 3.14159265358979 + (static_cast<int>(rng.below(90)) - 45);
            const char* id = children && rng.below(3) != 0 ? (made % 2 == 0 ? "person_child_a" : "person_child_b") : someone();
            if (luggage < 0 && std::strncmp(id, "person_woman", 12) == 0) id = "person_man_b";
            if (luggage > 0 && made % luggage == luggage - 1 && std::strncmp(id, "person_child", 12) != 0) id = cases++ % 2 == 0 ? "person_traveller_a" : "person_traveller_b";
            if (place_yaw(id, x, y, rng.below(5) == 0 ? any_yaw() : face, 0.45)) ++made;
        }
    }
    // A cart with its horse in the shafts and the carter standing by. hitch: metres ahead of the origin.
    void cart(const char* id, double x, double y, double yaw, double hitch, bool horse = true) {
        set(id, x, y, yaw, 1.6);
        double hx = 0;
        double hy = 0;
        if (horse) {
            local(x, y, yaw, 0.0, -hitch, hx, hy);
            set("animal_horse_a", hx, hy, yaw, 1.2);
        }
        local(x, y, yaw, 1.5, -hitch + 0.6, hx, hy);
        set(rng.below(2) != 0 ? "person_man_b" : "person_man_c", hx, hy, yaw + 100.0, 0.4);
    }
    // A bench with people sitting on it (the seats are 0.45 m either side of the middle).
    void bench(double x, double y, double yaw, int sitters) {
        set("prop_life_bench_a", x, y, yaw, 0.9);
        const double seats[2] = {-0.45, 0.45};
        for (int k = 0; k < sitters && k < 2; ++k) {
            double sx = 0;
            double sy = 0;
            local(x, y, yaw, seats[k], 0.018, sx, sy);
            place_yaw(k == 0 ? "person_seated_a" : "person_seated_b", sx, sy, yaw, 0.1);
        }
    }

    // A road or lane along a chain of tiles (each leg runs along one axis).
    void path(Ground gr, std::initializer_list<std::pair<int, int>> pts) {
        const std::pair<int, int>* prev = nullptr;
        for (const std::pair<int, int>& p : pts) {
            if (prev != nullptr) {
                for (int y = std::min(prev->second, p.second); y <= std::max(prev->second, p.second); ++y)
                    for (int x = std::min(prev->first, p.first); x <= std::max(prev->first, p.first); ++x)
                        if (w.map.has_tile(x, y) && ground_at(x, y) != Ground::Water && (w.map.tile(x, y).flags & kTileBlocked) == 0) ground(x, y, x, y, gr);
            }
            prev = &p;
        }
    }

    // ---- Fields ------------------------------------------------------------------------
    // Every parcel has a number; where two numbers meet there is a boundary of some kind.
    int fid[kW][kH] = {};
    int parcels = 0;
    std::map<int, const char*> enclosed; // parcels that are fenced or walled all round (stock)
    int parcel(int x0, int y0, int x1, int y1, Ground gr, int rows, int stage) {
        const int id = ++parcels;
        const int tone = static_cast<int>(rng.below(16));
        for (int y = std::max(0, y0); y <= std::min(kH - 1, y1); ++y)
            for (int x = std::max(0, x0); x <= std::min(kW - 1, x1); ++x) {
                if (!soft(x, y) || tdist(x * 8.0 + 4, y * 8.0 + 4) < 6.6) continue;
                const Ground was = ground_at(x, y);
                if (fid[x][y] == 0 && was != Ground::Grass && was != Ground::Meadow) continue; // woods, gardens, gravel bars stay
                ground(x, y, x, y, gr, rows | (stage << 2) | (tone << 4));
                fid[x][y] = id;
            }
        return id;
    }
    // A field cut on the slant: the part of a block that lies beyond a 45 degree line. north_east:
    // the line runs south-west to north-east and the tiles to its south-east are taken; otherwise
    // it runs north-west to south-east and the tiles to its north-east are taken. `at` moves the
    // line across the block. The ground keeps a stair-step along the cut; the boundary laid on it
    // is one straight slanted hedge, and the crop rows run parallel to it.
    int slant(int x0, int y0, int x1, int y1, bool north_east, int at, Ground gr, int stage) {
        const int id = ++parcels;
        const int tone = static_cast<int>(rng.below(16));
        for (int y = std::max(0, y0); y <= std::min(kH - 1, y1); ++y)
            for (int x = std::max(0, x0); x <= std::min(kW - 1, x1); ++x) {
                if ((north_east ? (x - x0) - (y - y0) : (x - x0) + (y - y0)) < at) continue;
                if (!soft(x, y) || tdist(x * 8.0 + 4, y * 8.0 + 4) < 6.6) continue;
                const Ground was = ground_at(x, y);
                if (fid[x][y] == 0 && was != Ground::Grass && was != Ground::Meadow) continue;
                ground(x, y, x, y, gr, (north_east ? 2 : 3) | (stage << 2) | (tone << 4));
                fid[x][y] = id;
            }
        return id;
    }
    // A furlong: a block of strips side by side, as the open fields were divided. along_y:
    // the strips run north-south. Strips differ in width and stop short at ragged ends.
    void furlong(int x0, int y0, int x1, int y1, bool along_y, int wmin, int wmax) {
        static const Ground kCrops[] = {Ground::FieldCereal, Ground::FieldCereal, Ground::FieldCereal, Ground::FieldRapeseed, Ground::FieldRoots, Ground::FieldRoots,
                                        Ground::FieldPloughed, Ground::FieldPloughed, Ground::Pasture, Ground::Meadow, Ground::Meadow, Ground::FieldCereal};
        Ground last = Ground::Count;
        for (int at = along_y ? x0 : y0; at <= (along_y ? x1 : y1);) {
            const int wd = wmin + static_cast<int>(rng.below(static_cast<u32>(wmax - wmin + 1)));
            Ground crop = kCrops[rng.below(12)];
            if (crop == last) crop = kCrops[rng.below(12)];
            last = crop;
            const int trim_a = rng.below(4) == 0 ? 1 + static_cast<int>(rng.below(2)) : 0;
            const int trim_b = rng.below(4) == 0 ? 1 + static_cast<int>(rng.below(2)) : 0;
            const int stage = crop == Ground::FieldCereal ? static_cast<int>(rng.below(3)) : 0;
            const int rows = rng.below(6) == 0 ? (along_y ? 0 : 1) : (along_y ? 1 : 0); // now and then ploughed across
            const int hi = std::min(at + wd - 1, along_y ? x1 : y1);
            if (along_y) parcel(at, y0 + trim_a, hi, y1 - trim_b, crop, rows, stage);
            else parcel(x0 + trim_a, at, x1 - trim_b, hi, crop, rows, stage);
            at += wd;
        }
    }
    // Hedges, fences, walls, or nothing but a change of crop, wherever two parcels meet.
    void field_boundaries() {
        for (int hy = 1; hy < kH * 2; ++hy) {
            for (int hx = 1; hx < kW * 2; ++hx) {
                if (((hx ^ hy) & 1) == 0) continue;
                const bool along_x = (hx & 1) != 0;
                const int tx = along_x ? (hx - 1) / 2 : hx / 2;
                const int ty = along_x ? hy / 2 : (hy - 1) / 2;
                const int ax = along_x ? tx : tx - 1;
                const int ay = along_x ? ty - 1 : ty;
                if (!w.map.has_tile(ax, ay) || !w.map.has_tile(tx, ty)) continue;
                const int a = fid[ax][ay];
                const int b = fid[tx][ty];
                if (a == b) continue;
                const int lo = std::min(a, b);
                const int hi = std::max(a, b);
                const char* id = nullptr;
                const auto ea = enclosed.find(a);
                const auto eb = enclosed.find(b);
                const double pick = hash01(lo, hi, 77);
                int owner = 0;
                if (ea != enclosed.end()) id = ea->second, owner = a;
                else if (eb != enclosed.end()) id = eb->second, owner = b;
                else if (lo == 0) id = pick < 0.56 ? "hedge_8m_a" : (pick < 0.66 ? "prop_rail_fence_8m" : nullptr); // a field against a lane, a wood or open grass
                else id = pick < 0.40 ? "hedge_8m_a" : (pick < 0.58 ? "hedge_8m_b" : (pick < 0.68 ? "prop_rail_fence_8m" : (pick < 0.76 ? "prop_village_wall_stone_8m" : nullptr)));
                want_edge(id, hx, hy, owner);
            }
        }
    }
};

} // namespace

// A building by the tile of its south-west corner. rot: 0 front faces south, 1 east, 2 north, 3 west.
struct Bld {
    const char* id;
    int x, y, rot;
};
const Bld kBuildings[] = {
    // The railway.
    {"station_building_a", 23, 18, 3}, // front to platform 1
    {"signal_box_a", 23, 10, 3},       // by the level crossing, looking down the yard
    {"water_tower_a", 23, 25, 0},
    {"coal_stage_a", 17, 16, 1},       // faces the back siding
    {"prop_rail_hut", 32, 53, 0},      // platelayers' hut in the cutting before the tunnel
    {"prop_rail_hut", 53, 30, 3},      // and by the river bridge
    // The market square: an L of paving with an arm to the east and a nook to the north.
    {"inn_a", 28, 20, 0},
    {"shop_a", 32, 19, 0},
    {"shop_b", 33, 19, 0},
    {"house_corner_a", 27, 19, 1},
    {"shop_b", 27, 17, 1},
    {"house_terrace_a", 27, 16, 1},
    {"shop_a", 28, 15, 2},
    {"house_terrace_a", 30, 15, 2},
    {"shop_b", 31, 15, 2},
    {"house_corner_a", 32, 16, 2},
    {"house_terrace_b", 33, 16, 2},
    // High Street, east to the church.
    {"house_timber_a", 34, 17, 2},
    {"house_terrace_a", 34, 19, 0},
    {"house_terrace_b", 35, 19, 0},
    {"school_a", 35, 17, 2},
    {"house_cottage_b", 36, 17, 2},
    {"smithy_a", 37, 18, 2},
    {"house_cottage_a", 38, 18, 2},
    {"church_a", 38, 21, 0},           // on its rise, in a walled yard
    {"house_villa_a", 41, 20, 0},      // the vicarage
    // Station Road, the forecourt and Railway Terrace.
    {"house_terrace_a", 26, 19, 0},
    {"house_terrace_b", 26, 17, 2},
    {"shop_a", 24, 20, 0},
    {"house_terrace_a", 25, 20, 0},
    {"house_terrace_a", 24, 16, 3},
    {"house_terrace_b", 24, 15, 3},
    {"house_terrace_a", 24, 14, 3},
    {"house_terrace_b", 24, 13, 3},
    // Pond Lane, a dead end behind the inn.
    {"house_villa_a", 28, 21, 3},
    {"house_cottage_a", 26, 21, 1},
    // Bridge Street, down to the river.
    {"house_terrace_a", 30, 21, 1},
    {"house_terrace_b", 30, 22, 1},
    {"house_cottage_a", 30, 23, 1},
    {"shop_b", 32, 21, 3},
    {"house_timber_a", 32, 22, 3},
    {"house_cottage_c", 33, 23, 3},
    {"house_cottage_b", 31, 24, 1},
    {"house_cottage_c", 31, 26, 1},
    {"house_cottage_a", 32, 28, 1},
    {"house_timber_a", 30, 32, 2},     // the mill house by the weir (the wheel has no asset yet)
    // South Street and West Lane.
    {"house_terrace_b", 28, 14, 1},
    {"house_cottage_a", 28, 12, 2},
    {"house_terrace_a", 30, 14, 3},
    {"house_cottage_b", 30, 13, 3},
    {"house_cottage_c", 31, 11, 3},
    {"house_cottage_a", 29, 10, 1},
    {"house_timber_a", 31, 9, 3},
    {"house_villa_a", 27, 10, 3},
    {"house_cottage_b", 25, 12, 1},
    // Church Farm: the farm the village grew round.
    {"farmhouse_a", 33, 13, 0},
    {"barn_a", 35, 12, 0},
    {"shed_cart_a", 34, 11, 2},
    // Meadow Farm, in the south-west.
    {"farmhouse_a", 8, 8, 0},
    {"barn_a", 6, 8, 0},
    {"shed_cart_a", 5, 7, 1},
    {"shed_cart_a", 7, 6, 2},
    // Home Farm, north of the river.
    {"farmhouse_a", 37, 44, 0},
    {"barn_a", 40, 44, 0},
    {"shed_cart_a", 36, 44, 0},
    {"shed_cart_a", 38, 42, 2},
    // The windmill on its knoll, sails to the west: into the afternoon sun.
    {"windmill_tower_a", 13, 16, 3},
};

// Small orchards: tile rectangles (x0, y0, x1, y1).
const int kCloses[][4] = {{37, 12, 38, 14}, {35, 22, 36, 23}, {10, 6, 11, 7}, {25, 24, 26, 25}, {41, 44, 42, 45}, {32, 6, 33, 7},
                          {38, 16, 39, 17}, {33, 29, 34, 30}, {44, 22, 45, 23}, {28, 9, 28, 10}, {34, 14, 34, 16}, {10, 10, 11, 10}};

int main(int argc, char** argv) {
    std::string out_path = "content/maps/hollowbrook.wbmap";
    std::string content_dir = "content";
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--out") == 0) out_path = argv[i + 1];
        if (std::strcmp(argv[i], "--content") == 0) content_dir = argv[i + 1];
    }
    std::string err;
    Gen g;
    g.content = load_content_dir(content_dir.c_str(), &err);
    if (g.content == nullptr) {
        std::fprintf(stderr, "mapgen: %s\n", err.c_str());
        return 1;
    }
    g.rng.seed(kSeed);
    g.fixed.assign((kW + 1) * (kH + 1), -1);
    g.height.assign((kW + 1) * (kH + 1), 0);

    // ---- 1. The railway, on paper -------------------------------------------------
    // The loop, clockwise from the level crossing south of the station.
    Route loop;
    loop.t = Turtle::at(22, 8, kEdgeS, 0);
    loop.level = kTerrace;
    loop.fwd(18);    // column 22 northwards, y 8..25: the crossing, the points, the platforms (y 12..23)
    loop.right();
    loop.fwd(6);     // the S-bend out of the station, on the embankment above the pond
    loop.left();
    loop.fwd(2);     // column 25, y 29..30: 16 m of straight, so the curve is over before the viaduct's abutment
    loop.bridge(10); // the viaduct, y 31..40
    loop.fwd(2);
    loop.up(3);      // the climb up the north bank: level 12
    loop.fwd(1);     // y 46
    loop.right();
    loop.fwd(11);    // the long diagonal up through the cutting
    loop.right();
    loop.fwd(3);     // row 52 eastwards from x 31
    loop.up(2);      // level 14
    loop.fwd(2);
    loop.tunnel(9);  // under the spur, x 38..46
    loop.fwd(5);
    loop.right();
    loop.fwd(7);     // round to the south
    loop.right();
    loop.fwd(1);     // column 55 southwards from y 48
    loop.down(4);    // level 10
    loop.fwd(2);
    loop.right();
    loop.fwd(6);     // the S-bend down to the river
    loop.left();
    loop.fwd(1);     // column 52 southwards from y 38
    loop.down(4);    // level 6
    loop.fwd(6);     // along the river, on the flood plain
    loop.bridge(5);  // the low river bridge, y 27..23
    loop.fwd(2);     // the lane's level crossing is at y 21
    loop.up(3);      // level 9
    loop.fwd(2);
    loop.right();
    loop.fwd(17);    // the long diagonal through the ridge cutting
    loop.right();
    loop.fwd(8);     // row 7 westwards, x 43..36
    loop.left();
    loop.fwd(6);     // the S-bend of the south side
    loop.right();
    loop.fwd(7);     // row 4, x 32..26; South Street crosses at x 30
    loop.right();
    loop.fwd(7);     // round into the station
    loop.right();
    if (loop.t.hx != 45 || loop.t.hy != 16 || loop.t.heading != 0 || loop.level != kTerrace) {
        std::fprintf(stderr, "mapgen: the loop does not close (ends at %d,%d heading %u level %d)\n", loop.t.hx, loop.t.hy, loop.t.heading, loop.level);
        return 1;
    }
    const auto branch = [](int x, int y, std::initializer_list<int> moves) { // moves: +n forward, -1 turn left, -2 turn right
        Route r;
        r.t = Turtle::at(x, y, kEdgeS, 0);
        r.level = kTerrace;
        for (const int m : moves) {
            if (m == -1) r.left();
            else if (m == -2) r.right();
            else r.fwd(m);
        }
        return r;
    };
    const Route p2 = branch(22, 10, {-1, 2, -2, 14, -2, 2});      // platform 2: column 21, y 11..24; back into the main line in row 25, where the S-bend begins
    const Route siding = branch(21, 11, {-1, 2, -2, 12, -2, 2});  // the goods loop: column 20, y 12..23; back into platform 2's track in row 24
    const Route yard_a = branch(20, 12, {-1, 2, -2, 8});          // the shed road: column 19, y 13..20
    const Route yard_b = branch(19, 13, {-1, 2, -2, 6});          // the coal road: column 18, y 14..19
    const Route headshunt = branch(20, 9, {3});                   // column 20, y 9..11
    const Route* const routes[] = {&loop, &p2, &siding, &yard_a, &yard_b, &headshunt};

    // ---- 2. What the land must do --------------------------------------------------
    for (const Route* r : routes) {
        for (const TrackTile& t : r->tiles) {
            if (t.layer != kLayerSurface) continue;
            const Edge in = t.dir != 0 ? kPieceEndB[t.piece] : kPieceEndA[t.piece];
            const Edge edges[2] = {in, opposite_edge(in)};
            const int levels[2] = {t.lv_in, t.lv_out};
            if (t.lv_in == t.lv_out) {
                g.fix_tile(t.x, t.y, t.lv_in);
                continue;
            }
            for (int k = 0; k < 2; ++k) {
                switch (edges[k]) {
                case kEdgeS: g.fix(t.x, t.y, levels[k]); g.fix(t.x + 1, t.y, levels[k]); break;
                case kEdgeN: g.fix(t.x, t.y + 1, levels[k]); g.fix(t.x + 1, t.y + 1, levels[k]); break;
                case kEdgeW: g.fix(t.x, t.y, levels[k]); g.fix(t.x, t.y + 1, levels[k]); break;
                default: g.fix(t.x + 1, t.y, levels[k]); g.fix(t.x + 1, t.y + 1, levels[k]); break;
                }
            }
        }
    }
    // The ford: a gravel shoal across the river with its top exactly at the water's surface.
    for (int y = 38; y <= 40; ++y)
        for (int x = 44; x <= 45; ++x) g.fix(x, y, kWaterLow);
    // Water: the bed, and a bank one level above the water (unless the railway already decided).
    for (int y = 0; y <= kH; ++y)
        for (int x = 0; x <= kW; ++x) {
            const int h = water_corner(x, y);
            if (h >= 0 && g.fixed[Gen::ci(x, y)] < 0) g.fix(x, y, h);
        }
    // Level ground where people built on it.
    g.fix_rect(17, 8, 23, 26, kTerrace);   // the station and the goods yard
    g.fix_rect(23, 9, 33, 22, kTerrace);   // the old middle of the village
    g.fix_rect(37, 20, 40, 24, 11);        // the churchyard
    g.fix_rect(5, 6, 9, 9, kTerrace);      // Meadow Farm
    g.fix_rect(36, 42, 40, 45, 7);         // Home Farm, on the valley side
    g.fix_rect(13, 16, 14, 17, 15);        // the top of the mill knoll
    g.fix_tile(30, 32, 4);                 // the mill house, just above the tail water
    // Every other building stands level at whatever height the land has there.
    for (const Bld& b : kBuildings) {
        const ObjectType& t = g.content->objects[static_cast<std::size_t>(g.type(b.id))];
        const int fw = (b.rot & 1) != 0 ? t.fp_h : t.fp_w;
        const int fh = (b.rot & 1) != 0 ? t.fp_w : t.fp_h;
        int level = -1;
        for (int y = b.y; y <= b.y + fh; ++y)
            for (int x = b.x; x <= b.x + fw; ++x)
                if (g.fixed[Gen::ci(x, y)] >= 0) level = std::max(level, g.fixed[Gen::ci(x, y)]);
        if (level < 0) level = static_cast<int>(std::lround(natural(b.x + fw / 2.0, b.y + fh / 2.0)));
        g.fix_rect(b.x, b.y, b.x + fw - 1, b.y + fh - 1, level);
    }
    // Fixed corners next to each other must already agree with the slope rule.
    for (int y = 0; y <= kH; ++y)
        for (int x = 0; x <= kW; ++x) {
            const int f = g.fixed[Gen::ci(x, y)];
            if (f < 0) continue;
            for (int e = 1; e <= 2; ++e) {
                const int nx = x + kEdgeDx[e];
                const int ny = y + kEdgeDy[e];
                if (nx > kW || ny > kH || g.fixed[Gen::ci(nx, ny)] < 0) continue;
                if (std::abs(g.fixed[Gen::ci(nx, ny)] - f) > kMaxCornerStep) {
                    std::fprintf(stderr, "mapgen: corners %d,%d (level %d) and %d,%d (level %d) are too far apart\n", x, y, f, nx, ny, g.fixed[Gen::ci(nx, ny)]);
                    ++g.failures;
                }
            }
        }

    // ---- 3. The land ---------------------------------------------------------------
    for (int y = 0; y <= kH; ++y)
        for (int x = 0; x <= kW; ++x) {
            const int f = g.fixed[Gen::ci(x, y)];
            g.height[Gen::ci(x, y)] = f >= 0 ? f : static_cast<int>(std::lround(natural(x, y)));
        }
    // Free corners give way until no edge is steeper than 3 levels (the rule allows 4).
    for (int pass = 0; pass < 200; ++pass) {
        bool changed = false;
        for (int y = 0; y <= kH; ++y) {
            for (int x = 0; x <= kW; ++x) {
                if (g.fixed[Gen::ci(x, y)] >= 0) continue;
                int lo = 0;
                int hi = kMaxHeight;
                for (int e = 0; e < 4; ++e) {
                    const int nx = x + kEdgeDx[e];
                    const int ny = y + kEdgeDy[e];
                    if (nx < 0 || ny < 0 || nx > kW || ny > kH) continue;
                    lo = std::max(lo, g.height[Gen::ci(nx, ny)] - 3);
                    hi = std::min(hi, g.height[Gen::ci(nx, ny)] + 3);
                }
                int& h = g.height[Gen::ci(x, y)];
                const int want = lo > hi ? (lo + hi) / 2 : std::clamp(h, lo, hi);
                if (want != h) {
                    h = want;
                    changed = true;
                }
            }
        }
        if (!changed) break;
    }
    // The tunnel needs the hill over it, and a bridge needs the land under it.
    for (const TrackTile& t : loop.tiles) {
        if (t.layer == kLayerSurface) continue;
        for (int dy = 0; dy <= 1; ++dy)
            for (int dx = 0; dx <= 1; ++dx) {
                const int h = g.height[Gen::ci(t.x + dx, t.y + dy)];
                if (t.layer == kLayerTunnel ? h < t.lv_in : h > t.lv_in) {
                    std::fprintf(stderr, "mapgen: the land is in the way of the %s at %d,%d (level %d, track %d)\n", t.layer == kLayerTunnel ? "tunnel" : "bridge", t.x, t.y, h, t.lv_in);
                    ++g.failures;
                }
            }
    }

    g.w.init(g.content, kW, kH, 0, kSeed);
    g.w.map.name = "Hollowbrook";
    g.w.companies[0].name = "Hollowbrook Valley Railway";
    for (int y = 0; y <= kH; ++y)
        for (int x = 0; x <= kW; ++x) g.w.map.set_corner(x, y, g.height[Gen::ci(x, y)]);
    int bx = 0;
    int by = 0;
    if (!g.w.map.heights_valid(&bx, &by)) {
        std::fprintf(stderr, "mapgen: the land breaks the slope rule at corner %d,%d\n", bx, by);
        return 1;
    }
    g.run(cmd::set_calendar_date(1905, 131), "calendar"); // 12 May

    // ---- 4. Water --------------------------------------------------------------------
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            const int lv = water_level_near(x, y);
            if (lv != 0 && g.w.map.tile_low(x, y) < lv) g.run(cmd::set_water(x, y, x, y, lv), "water");
        }

    // ---- 5. The railway, for real ------------------------------------------------------
    for (const Route* r : routes) {
        for (std::size_t i = 0; i < r->tiles.size(); ++i) {
            const TrackTile& t = r->tiles[i];
            if (t.layer == kLayerSurface) {
                const CmdResult res = g.w.execute(cmd::build_track(t.x, t.y, piece_bit(t.piece)));
                if (!res.ok() && res.err != Err::AlreadyBuilt) {
                    std::fprintf(stderr, "mapgen: track at %d,%d: %s\n", t.x, t.y, err_text(res.err));
                    ++g.failures;
                }
                continue;
            }
            std::size_t j = i;
            while (j + 1 < r->tiles.size() && r->tiles[j + 1].layer == t.layer) ++j;
            const TrackTile& e = r->tiles[j];
            g.run(t.layer == kLayerBridge ? cmd::build_bridge(t.x, t.y, e.x, e.y, t.lv_in) : cmd::build_tunnel(t.x, t.y, e.x, e.y, t.lv_in), "structure");
            i = j;
        }
    }
    // One station: the goods loop, platform 2 and platform 1 on the main line. Its tracks are
    // numbered in tile order, so look them up by their column (track_of, below).
    const u32 station = g.run(cmd::build_station(20, 14, kAxisNS, 10, 0), "station").id;
    g.run(cmd::build_station(21, 12, kAxisNS, 12, kTilePlatformA, station), "station"); // platform on the west side
    g.run(cmd::build_station(22, 12, kAxisNS, 12, kTilePlatformB, station), "station"); // platform on the east side, by the building
    g.run(cmd::set_name(1, station, "Hollowbrook"), "name");

    // How far every point is from the nearest track: nothing is planted in the way.
    present::Terrain terrain;
    terrain.build(g.w.map);
    present::TrackGeometry geo;
    {
        present::GeometryOptions opt;
        opt.straight_step_m = 1.0;
        opt.curve_step_m = 0.5;
        present::build_track_geometry(g.w.map, &terrain, opt, geo);
        g.build_gauge(geo);
        g.track_dist.assign(static_cast<std::size_t>(kW * 8) * (kH * 8), 99.0);
        g.front.assign(static_cast<std::size_t>(kW * 8) * (kH * 8), 0);
        for (const present::CentreLine& line : geo.lines) {
            for (const present::RailSample& s : line.samples) {
                if (s.layer == kLayerTunnel && terrain.height(s.pos.x, s.pos.y) - s.pos.z > 2.0) continue; // under the hill
                // The camera looks north-east and 40 degrees down: a tall tree up to 22 m south-west
                // of the rails stands between the lens and the train.
                for (double t = 0.0; t <= 22.0; t += 0.7)
                    for (double u = -3.5; u <= 3.5; u += 0.7) {
                        const int fx = static_cast<int>(s.pos.x - t * 0.7071 + u * 0.7071);
                        const int fy = static_cast<int>(s.pos.y - t * 0.7071 - u * 0.7071);
                        if (fx >= 0 && fy >= 0 && fx < kW * 8 && fy < kH * 8) g.front[static_cast<std::size_t>(fy) * (kW * 8) + static_cast<std::size_t>(fx)] = 1;
                    }
                for (int iy = static_cast<int>(s.pos.y) - 14; iy <= static_cast<int>(s.pos.y) + 14; ++iy) {
                    for (int ix = static_cast<int>(s.pos.x) - 14; ix <= static_cast<int>(s.pos.x) + 14; ++ix) {
                        if (ix < 0 || iy < 0 || ix >= kW * 8 || iy >= kH * 8) continue;
                        double& d = g.track_dist[static_cast<std::size_t>(iy) * (kW * 8) + static_cast<std::size_t>(ix)];
                        d = std::min(d, std::hypot(ix + 0.5 - s.pos.x, iy + 0.5 - s.pos.y));
                    }
                }
            }
        }
    }

    g.dice(0);
    // ---- 6. Ground: woods, water meadows, gravel bars, roads ---------------------------
    // Woods have ragged edges: the outline is a few named shapes pushed about by noise.
    const auto wood_edge = [](double cx, double cy) { return 1.7 * fbm(cx / 6.0, cy / 6.0, 40) + 1.1 * fbm(cx / 2.3, cy / 2.3, 44); };
    g.dice(1);
    // Bays: fields and rough grass that run up into the ridge woods (some reach the map edge, so
    // the wood is not one band along it). Headlands: tongues of wood that come down off the
    // ridge towards the fields. Each is a centre and two radii, in tiles.
    static const double kBays[][4] = {{36.5, 56.6, 2.4, 2.6}, {11.5, 55.4, 2.6, 2.0}, {44.5, 60.4, 3.2, 1.9}, {26.4, 55.4, 2.0, 2.6}, {7.0, 62.2, 3.4, 2.4},
                                      {38.0, 63.2, 4.4, 1.7}, {55.6, 61.4, 3.0, 2.6}, {53.2, 55.2, 1.6, 2.8}, {20.4, 62.6, 3.2, 1.9}, {62.0, 55.0, 2.4, 3.0}, {1.0, 57.0, 1.8, 2.6}};
    static const double kHeads[][4] = {{9.0, 50.4, 3.6, 2.3}, {21.2, 51.4, 1.8, 3.4}, {48.2, 49.4, 1.8, 3.6}, {58.6, 52.6, 3.2, 2.2}, {34.0, 54.6, 2.2, 1.7}, {29.0, 57.0, 1.6, 2.4}};
    const auto wooded = [&](double cx, double cy) {
        const double e = wood_edge(cx, cy);
        const double h = natural(cx, cy);
        if (cy > 48.0) {
            for (const auto& b : kBays)
                if (d_ellipse(cx, cy, b[0], b[1], b[2], b[3]) < 0.6 * e) return false;
            if (std::fabs((cy - 52.5) - 1.5 * (cx - 26.0)) < 0.8 && cx > 26.0 && cx < 33.5) return false; // the slanting ride up from the cutting
        }
        if (cy > 49.0 && h > 16.9 + 2.6 * e + 3.2 * fbm(cx / 13.0, cy / 13.0, 46)) {           // the ridge and the spur, in stands
            if (std::hypot((cx - 17.5) / 5.2, (cy - 57.0) / 3.4) < 1.0 + 0.3 * e) return false;  // the high pasture, open to the sky
            if (std::hypot((cx - 31.0) / 3.4, (cy - 59.5) / 2.2) < 1.0 + 0.4 * e) return false;  // a clearing with a hay meadow
            if (std::fabs(cx - 51.5 - 0.25 * (cy - 55.0)) < 0.55 && cy > 54.0) return false;     // a ride up through the trees
            if (std::hypot((cx - 59.0) / 2.4, (cy - 57.0) / 1.8) < 1.0) return false;            // a felled patch
            return true;
        }
        for (const auto& hd : kHeads)
            if (d_ellipse(cx, cy, hd[0], hd[1], hd[2], hd[3]) < 0.7 * e) return true;
        if (d_ellipse(cx, cy, 13.5, 44.2, 6.8, 2.9) < 0.7 * e) return true;                      // Pond Wood, on the north shore
        if (d_ellipse(cx, cy, 4.0, 53.5, 5.5, 6.0) < 0.9 * e) return true;                       // the north-west hanger
        if (d_ellipse(cx, cy, 60.2, 38.5, 3.0, 4.6) < 0.8 * e) return true;                      // East Hill wood
        if (d_ellipse(cx, cy, 3.4, 22.6, 2.3, 3.4) < 0.6 * e) return true;                       // Cuckoo Copse, west
        if (d_ellipse(cx, cy, 56.6, 10.4, 2.2, 1.5) < 0.5 * e) return true;                      // a copse on the ridge end
        if (d_ellipse(cx, cy, 18.6, 2.3, 2.6, 1.4) < 0.5 * e) return true;                       // and one in the south
        return false;
    };
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            if (x == 29 && (y == 33 || y == 38)) (void)g.rng.below(16); // (the tail pool's two end tiles were meadow when the valley was laid out: they still take their turn at the dice)
            if (g.ground_at(x, y) == Ground::Water || !g.soft(x, y)) continue;
            const double cx = x + 0.5;
            const double cy = y + 0.5;
            const double dw = std::min(d_upper(std::min(cx, kWeirX), cy), d_lower(std::max(cx, kWeirX), cy));
            Ground gr = Ground::Grass;
            if (wooded(cx, cy)) gr = Ground::ForestFloor;
            else if (dw < 2.6 + 1.2 * fbm(cx / 5.0, cy / 5.0, 43)) gr = Ground::Meadow; // water meadows
            else if (cy > 40.0 && fbm(cx / 6.0, cy / 6.0, 41) > 0.14) gr = Ground::Meadow;
            if (gr != Ground::Grass) g.ground(x, y, x, y, gr, static_cast<int>(g.rng.below(16)) << 4);
        }
    }
    g.dice(2);
    // Shallow gravel on the inside of the bends, and at the ford.
    const auto gravel_bar = [&](double cx, double cy, double r) {
        for (int y = static_cast<int>(cy - r); y <= static_cast<int>(cy + r); ++y)
            for (int x = static_cast<int>(cx - r); x <= static_cast<int>(cx + r); ++x)
                if (g.w.map.has_tile(x, y) && g.soft(x, y) && std::hypot(x + 0.5 - cx, y + 0.5 - cy) < r && g.hard_dist(x * 8.0 + 4, y * 8.0 + 4, true) < 4.5) g.ground(x, y, x, y, Ground::Sand);
    };
    gravel_bar(6.0, 40.6, 1.8);   // inside the second bend of the upper river
    gravel_bar(8.6, 37.2, 1.6);
    gravel_bar(31.6, 34.3, 1.3);  // either side of the weir's tail pool, where it narrows and the stream drops its stones
    gravel_bar(31.6, 37.7, 1.3);
    gravel_bar(39.6, 37.0, 1.9);  // inside the bend below the village
    gravel_bar(46.4, 34.6, 2.0);  // the head of the slow reach
    gravel_bar(50.6, 28.4, 1.7);
    gravel_bar(44.5, 40.4, 1.5);  // the ford
    gravel_bar(44.5, 37.2, 1.5);

    g.ground(17, 12, 19, 21, Ground::Gravel);        // the goods yard
    g.ground(17, 9, 19, 11, Ground::Gravel);         // its entrance from the lane
    g.ground(20, 9, 22, 26, Ground::Gravel);         // the station's tracks
    g.ground(23, 11, 23, 25, Ground::Paving);        // behind platform 1
    g.ground(24, 17, 25, 19, Ground::Paving);        // the station forecourt
    g.ground(28, 16, 31, 19, Ground::Paving);        // the market square ...
    g.ground(32, 17, 33, 18, Ground::Paving);        // ... its arm to the east ...
    g.ground(30, 20, 31, 20, Ground::Paving);        // ... and the nook where Bridge Street leaves
    g.path(Ground::RoadCobble, {{26, 18}, {27, 18}});                                     // Station Road
    g.path(Ground::RoadCobble, {{34, 18}, {36, 18}, {36, 19}, {43, 19}});                 // High Street, with its dog-leg
    g.path(Ground::RoadCobble, {{37, 20}, {37, 21}});                                     // Church Lane
    g.path(Ground::LaneDirt, {{37, 22}, {37, 24}, {40, 24}});                             // the churchyard path, round the tower end and the north side
    g.path(Ground::RoadCobble, {{31, 21}, {31, 23}, {32, 23}, {32, 27}, {33, 27}, {33, 34}}); // Bridge Street
    g.path(Ground::RoadCobble, {{29, 15}, {29, 12}, {30, 12}, {30, 5}});                  // South Street
    g.path(Ground::RoadCobble, {{30, 4}, {30, 0}});                                       // over the line and away south, between the poplars
    g.path(Ground::RoadCobble, {{28, 13}, {26, 13}, {26, 8}, {21, 8}});                   // West Lane, down to the crossing
    g.path(Ground::RoadCobble, {{27, 20}, {27, 23}, {26, 23}});                           // Pond Lane
    g.path(Ground::LaneDirt, {{31, 12}, {33, 12}});                                       // into Church Farm
    g.ground(34, 12, 34, 13, Ground::Gravel);                                             // its yard
    g.path(Ground::LaneDirt, {{20, 8}, {9, 8}, {9, 7}});                                  // west past the mill to Meadow Farm
    g.ground(6, 7, 8, 7, Ground::Gravel);
    g.path(Ground::LaneDirt, {{16, 9}, {16, 12}, {15, 12}, {15, 15}});                    // up the knoll to the mill
    g.path(Ground::LaneDirt, {{12, 8}, {12, 11}, {11, 11}, {11, 14}, {9, 14}});           // to the field pond
    g.path(Ground::LaneDirt, {{32, 31}, {31, 31}, {31, 32}});                             // to the mill house
    g.path(Ground::LaneDirt, {{43, 20}, {43, 26}, {44, 26}, {44, 36}});                   // Ford Lane ...
    g.path(Ground::LaneDirt, {{44, 41}, {44, 43}, {41, 43}});                             // ... and up from the ford to Home Farm
    g.ground(36, 43, 40, 43, Ground::Gravel);                                             // Home Farm's yard
    g.ground(38, 44, 39, 44, Ground::Gravel);
    g.path(Ground::LaneDirt, {{43, 21}, {47, 21}, {47, 22}, {51, 22}, {51, 21}, {63, 21}}); // the east lane, over the line at (52, 21)
    // Bridge Street meets the stone bridge, and a lane goes on to Home Farm.
    {
        int y0 = 99;
        int y1 = -1;
        for (int y = 30; y <= 40; ++y)
            if (g.ground_at(33, y) == Ground::Water) {
                y0 = std::min(y0, y);
                y1 = std::max(y1, y);
            }
        if (y1 - y0 == 1) {
            g.building("bridge_road_stone_a", 33, y0, 0);
        } else {
            std::fprintf(stderr, "mapgen: the river is %d tiles wide at Bridge Street (y %d..%d), the bridge needs 2\n", y1 - y0 + 1, y0, y1);
            ++g.failures;
        }
        g.path(Ground::LaneDirt, {{33, y1 + 1}, {33, 43}, {35, 43}});
    }
    g.ground(44, 37, 44, 40, Ground::Sand); // the ford: a gravel shoal just at the surface

    // ---- 7. Buildings ------------------------------------------------------------------
    for (const Bld& b : kBuildings) g.building(b.id, b.x, b.y, b.rot);

    g.dice(3);
    // ---- 8. The station and the goods yard --------------------------------------------
    // Track centres: goods loop x 164, platform 2 x 172, main line x 180 (metres). Platform 1
    // lies east of the main line (x 181.6..184), platform 2 west of its track (x 168..170.4).
    g.put("goods_shed_a", 156.0, 136.0, 0, 3.0);           // the shed road runs through it
    g.put("footbridge_a", 176.0, 172.0, 0, 1.0);           // across both platform tracks
    g.lineside("prop_rail_water_crane", 182.3, 194.5, 270); // at the platform's end, its jib along the track
    g.lineside("prop_rail_water_crane", 176.2, 189.0, 90);  // between the two platform tracks
    for (int k = 0; k < 6; ++k) {
        // Nothing stands on a platform's two end tiles: the platform comes down to the ground there.
        g.set("prop_life_lamp_gas_a", 183.3, 106.0 + k * 15.2, 0, 0.3);
        if (k < 5) g.set("prop_life_lamp_gas_a", 168.7, 107.0 + k * 18.5, 0, 0.3);
    }
    g.bench(183.4, 112.0, 270, 2);
    g.bench(183.4, 131.0, 270, 1);
    g.bench(183.4, 166.0, 270, 2);
    g.bench(168.6, 126.0, 90, 2);
    g.bench(168.6, 158.0, 90, 2);
    g.set("prop_life_luggage_trolley", 182.9, 140.5, 8);
    g.set("person_porter_a", 183.2, 142.2, 200);
    g.set("prop_life_trunks", 182.8, 121.0, 80);
    g.set("prop_life_trunks", 183.1, 176.5, 15);
    g.set("prop_life_trunks", 169.2, 141.0, 100);
    g.set("prop_life_milk_churns", 183.0, 180.4, 0);
    g.set("prop_life_milk_churns", 182.7, 182.6, 40);
    g.set("prop_life_crates", 183.2, 109.0, 20);
    g.set("person_stationmaster_a", 182.6, 150.0, 262);    // watching the train in from his door
    g.set("person_guard_a", 182.3, 118.0, 250);            // by where the brake coach stops
    g.people(182.9, 132.0, 0.8, 9.0, 7, 180.0, 132.0, false, 2);  // the waiting crowd, facing the track; every other one with luggage
    g.people(182.9, 160.0, 0.8, 11.0, 8, 180.0, 160.0, false, 2);
    g.people(182.9, 177.0, 0.8, 6.0, 4, 180.0, 177.0, false, 2);
    g.dice(4);
    // Platform 2 is the one the camera sees (the express hides platform 1 while it stands), so
    // the crowd is here too: people seeing others off, people waiting for the next train.
    g.side_stream(1);
    g.people(169.3, 117.0, 0.8, 11.0, 6, 172.0, 117.0, false, 3); // one in three with luggage: the others see them off
    g.people(169.3, 146.0, 0.8, 9.0, 5, 172.0, 146.0, false, 3);
    g.people(169.3, 172.0, 0.8, 11.0, 6, 172.0, 172.0, false, 3);
    g.resume(0x51c07adf98029e84ull, 0x282ae96e133c831ull, 0x1d5b2ecc885deaffull, 0x238cc5f0b675e5ffull);
    g.set("prop_life_luggage_trolley", 169.2, 166.0, 185);
    g.set("person_porter_a", 169.6, 168.0, 20);
    g.set("prop_life_trunks", 169.0, 108.5, 10);
    g.set("prop_life_milk_churns", 169.3, 181.6, 0);
    g.set("prop_life_crates", 169.1, 133.0, 70);
    g.side_stream(2);
    g.people(182.9, 106.0, 0.8, 1.6, 3, 180.0, 106.0, false, 2);  // by the brake coach's end, and beside the engine
    g.people(182.9, 181.6, 0.8, 1.6, 3, 180.0, 181.6, false, 2);
    g.resume(0x4e35bd4484d49886ull, 0x508a10b975ca40ceull, 0x3379b73a6d3bdfd7ull, 0xbd755fb828acdd71ull);
    g.people(196.0, 148.0, 5.0, 8.0, 5, 188.0, 152.0, false, 3);  // on the forecourt
    g.cart("prop_life_wagon_delivery", 200.5, 142.0, 185, 2.65);
    g.cart("prop_life_carriage", 196.5, 156.5, 5, 1.95, false);
    g.set("prop_life_postbox", 193.0, 159.2, 180, 0.3);
    g.set("prop_life_lamp_gas_a", 193.2, 137.0, 0, 0.3);
    g.set("prop_life_lamp_gas_a", 205.5, 159.0, 0, 0.3);
    g.dice(5);
    // Semaphores: a starter at the north end of each track, a home signal on each approach.
    // (Each is stood by Gen::lineside: clear of every track's loading gauge, the coach's sweep on the curves included.)
    g.lineside("prop_rail_signal_semaphore_a", 183.4, 197.5, 0);  // platform 1's starter, before the points
    g.lineside("prop_rail_signal_semaphore_a", 175.4, 184.0, 0);  // platform 2's, between the two platform tracks
    g.lineside("prop_rail_signal_semaphore_a", 160.6, 186.0, 0);  // the goods loop's, on the yard side
    g.lineside("prop_rail_signal_semaphore_a", 178.6, 60.0, 0);   // the home signal, on the outside of the curve into the station
    g.set("prop_rail_buffer_stop", 156.0, 167.4, 0);       // the ends of the two yard roads and the headshunt
    g.set("prop_rail_buffer_stop", 148.0, 159.4, 0);
    g.set("prop_rail_buffer_stop", 164.0, 72.6, 180);
    g.dice(6);
    // A lever beside every set of points: on the outside, clear of both roads.
    for (const auto& lv : {std::pair<double, double>{182.4, 80.5}, {169.4, 86.6}, {166.6, 98.8}, {158.6, 106.8}, {174.3, 197.5}, {177.4, 200.5}}) g.lineside("prop_rail_point_lever", lv.first, lv.second, 90);
    g.dice(7);
    // The yard: work in progress everywhere, clear of the rails.
    const double yard[][4] = { // x, y, yaw, kind (0 crates 1 barrels 2 sacks 3 churns 4 trolley 5 woodpile 6 handcart 7 wheelbarrow)
        {151.6, 124.0, 12, 0}, {152.4, 126.6, 80, 0}, {151.8, 129.4, 33, 2}, {152.2, 133.0, 0, 1}, {151.7, 139.0, 64, 0}, {152.3, 142.2, 10, 2}, {151.9, 146.5, 45, 3},
        {152.6, 150.0, 20, 4}, {144.0, 122.5, 8, 1}, {143.2, 126.0, 70, 1}, {142.8, 137.5, 30, 5}, {143.6, 146.0, 10, 0}, {143.0, 149.5, 55, 2}, {141.0, 153.5, 0, 5},
        {144.2, 156.0, 25, 6}, {139.5, 118.0, 300, 7}, {160.0, 104.0, 15, 0}, {159.6, 107.5, 50, 1}, {152.0, 112.0, 5, 2}, {140.0, 108.5, 70, 0}, {142.5, 101.0, 20, 3},
        {151.5, 158.0, 75, 0}, {152.6, 161.5, 15, 1}, {144.5, 163.5, 40, 2}, {139.0, 141.0, 85, 0}, {138.6, 144.2, 10, 0},
    };
    const char* const kYardKinds[] = {"prop_life_crates", "prop_life_barrels", "prop_life_sacks", "prop_life_milk_churns", "prop_life_luggage_trolley", "prop_life_woodpile", "prop_life_handcart", "prop_life_wheelbarrow"};
    for (const auto& y : yard) g.set(kYardKinds[static_cast<int>(y[3])], y[0], y[1], y[2], 0.8);
    g.cart("prop_life_wagon_delivery", 141.5, 92.0, 350, 2.65);  // loading at the yard gate
    g.cart("prop_life_cart_hay", 143.4, 113.0, 160, 2.55);
    g.cart("prop_life_wagon_delivery", 140.5, 141.2, 5, 2.65);   // coal being bagged at the stage: drawn up beside it
    // The yard's men work on its cart side, the strip west of the coal road (column 17) and the
    // ground by the gate: no figure stands on a tile that carries a siding. (Five stood between
    // the shed road and the coal road; the stream goes on from where they left it.
    // They are placed at the end of this block, so that nothing here sees them.)
    g.resume(0xaab1efdf5b7327f9ull, 0xf72a4918df018caeull, 0xbc3bbfd51e5c0b81ull, 0xe4eed74f48f09668ull);
    g.side_stream(9);
    g.post("person_labourer_a", 138.4, 136.9, 0);                // shovelling coal at the stage's north face
    g.post("person_labourer_a", 141.5, 137.0, 350);
    g.post("person_man_b", 137.6, 138.6, 300);                   // holding the sack
    g.resume(0xb5108601ce5b0963ull, 0x82c7d170a0c10053ull, 0xfbc9e9f9651c9a4bull, 0xd8074f39d99847b5ull);
    g.cart("prop_life_wagon_delivery", 139.6, 124.0, 180, 2.65); // a dray being loaded from the stacks
    g.side_stream(3);
    g.people(141.9, 150.0, 1.4, 9.0, 4, 148.0, 150.0, false, -1); // beside the coal road, on the cart side of it
    g.resume(0x8b63700236b3ab09ull, 0x7b1a5c6dbc09f381ull, 0x2cdbfebe7f299537ull, 0xdce8a55666b72a71ull);
    g.people(141.2, 119.5, 1.2, 2.0, 2, 139.6, 124.0, false, -1);
    g.set("prop_life_sacks", 145.2, 130.0, 15, 0.8);              // coal, bagged, at the stage
    g.set("prop_life_sacks", 145.0, 133.6, 80, 0.8);
    g.set("person_man_a", 186.4, 78.0, 260);                      // the crossing keeper at his gate
    // Level crossings: a timber deck and four gates each.
    const auto crossing = [&](int tx, int ty, bool track_ew) {
        const double cx = tx * 8.0 + 4.0;
        const double cy = ty * 8.0 + 4.0;
        g.put("prop_rail_crossing_deck", cx, cy, track_ew ? 1 : 0, 0.5);
        for (const double side : {-1.0, 1.0}) {
            if (track_ew) { // the road runs north-south
                g.put("prop_rail_crossing_gate", cx - 3.0, cy + side * 3.8, 0, 0.3);
                g.put("prop_rail_crossing_gate", cx + 3.0, cy + side * 3.8, 2, 0.3);
            } else {
                g.put("prop_rail_crossing_gate", cx + side * 3.8, cy - 3.0, 1, 0.3);
                g.put("prop_rail_crossing_gate", cx + side * 3.8, cy + 3.0, 3, 0.3);
            }
        }
    };
    crossing(22, 8, false);  // West Lane, south of the station
    crossing(30, 4, true);   // South Street
    crossing(52, 21, false); // the east lane
    g.set("person_woman_b", 236.5, 41.5, 20);   // waiting at the South Street gates
    g.set("person_child_a", 237.4, 41.9, 350);
    g.set("person_man_c", 410.5, 174.5, 80);
    g.aside(23, [&] {
        g.people(142.6, 114.6, 1.0, 2.4, 2, 143.4, 113.0, false, -1); // the yard's other five: by the hay cart
        g.people(146.0, 86.0, 3.0, 3.0, 3, 141.5, 92.0, false, -1);   // and at the yard gate, loading the wagon
    });

    g.dice(8);
    // ---- 9. The village ------------------------------------------------------------------
    // Gardens: the plots beside and behind the houses. Fences and hedges where they meet open land.
    for (int y = 5; y <= 33; ++y)
        for (int x = 23; x <= 44; ++x) {
            if (!g.soft(x, y) || g.ground_at(x, y) != Ground::Grass) continue;
            if (x >= 37 && x <= 40 && y >= 20 && y <= 24) continue; // the churchyard is no one's garden
            if (x == 24 && y == 25) continue;                       // beside the water tower: the forecourt's back, not a plot
            int houses = x == 24 && y == 26 ? 1 : 0;                // the plot at the embankment's foot (the tower stood by it till it moved a tile)
            for (int e = 0; e < 4; ++e) {
                const int nx = x + kEdgeDx[e];
                const int ny = y + kEdgeDy[e];
                if (g.w.map.has_tile(nx, ny) && (g.w.map.tile(nx, ny).flags & kTileBlocked) != 0) ++houses;
            }
            if (houses > 0) g.ground(x, y, x, y, Ground::Garden, static_cast<int>(g.rng.below(16)) << 4);
        }
    g.dice(9);
    // A second row of plots behind some of the first: long back gardens.
    for (int y = 5; y <= 33; ++y)
        for (int x = 23; x <= 44; ++x) {
            if (!g.soft(x, y) || g.ground_at(x, y) != Ground::Grass || hash01(x, y, 30) > 0.45) continue;
            if (x >= 37 && x <= 40 && y >= 20 && y <= 24) continue;
            bool next = false;
            for (int e = 0; e < 4; ++e) next = next || (g.w.map.has_tile(x + kEdgeDx[e], y + kEdgeDy[e]) && g.ground_at(x + kEdgeDx[e], y + kEdgeDy[e]) == Ground::Garden && hash01(x + kEdgeDx[e], y + kEdgeDy[e], 31) < 0.7);
            if (next) g.ground(x, y, x, y, Ground::Garden, 0xF0); // marked: the far end of a long plot
        }
    g.want_rect("prop_village_wall_stone_8m", 37, 20, 40, 24); // the churchyard wall (its gate is where Church Lane goes in)
    // Each household's plot is two tiles by three or so. Round it: a picket fence or a wall on
    // the street, a hedge or a fence at the back, and something or nothing between neighbours.
    const auto plot_of = [](int x, int y) { return ((x + ((y / 3) & 1)) / 2) * 64 + y / 3; };
    for (int y = 5; y <= 33; ++y)
        for (int x = 23; x <= 44; ++x) {
            if (g.ground_at(x, y) != Ground::Garden) continue;
            const int plot = plot_of(x, y);
            for (int e = 0; e < 4; ++e) {
                const int nx = x + kEdgeDx[e];
                const int ny = y + kEdgeDy[e];
                if (!g.w.map.has_tile(nx, ny)) continue;
                const Ground other = g.ground_at(nx, ny);
                const char* id = nullptr;
                if (other == Ground::Garden) {
                    const int theirs = plot_of(nx, ny);
                    if (theirs == plot || (e != 1 && e != 2)) continue; // one fence between two neighbours, not two
                    const double pick = hash01(std::min(plot, theirs), std::max(plot, theirs), 32);
                    id = pick < 0.5 ? "prop_village_fence_picket_8m" : (pick < 0.72 ? "hedge_8m_a" : nullptr);
                } else if (Gen::is_hard(other)) {
                    const double pick = hash01(plot, 1, 34);
                    id = pick < 0.42 ? "prop_village_fence_picket_8m" : (pick < 0.68 ? "prop_village_wall_brick_8m" : (pick < 0.84 ? "hedge_8m_a" : nullptr));
                } else {
                    const double pick = hash01(plot, 2, 34);
                    id = pick < 0.45 ? "hedge_8m_a" : (pick < 0.6 ? "hedge_8m_b" : (pick < 0.85 ? "prop_village_fence_picket_8m" : "prop_village_wall_brick_8m"));
                }
                g.want_edge(id, x * 2 + 1 + kEdgeDx[e], y * 2 + 1 + kEdgeDy[e]);
            }
        }
    g.dice(10);
    // What lies about in the gardens.
    {
        const char* const kGarden[] = {"prop_life_clothesline_bare", "prop_life_woodpile", "prop_life_wheelbarrow", "prop_life_beehives", "prop_life_barrels", "log_pile_a", "bush_c", "bush_a", "tree_apple_a", "prop_life_water_trough"};
        for (int y = 5; y <= 33; ++y)
            for (int x = 23; x <= 44; ++x) {
                if (g.ground_at(x, y) != Ground::Garden) continue;
                    g.sync(10, x, y);
                const int n = hash01(x, y, 33) < 0.25 ? 0 : (hash01(x, y, 33) < 0.7 ? 1 : 2);
                for (int k = 0; k < n; ++k) {
                    const char* id = kGarden[g.rng.below(10)];
                    const double px = x * 8.0 + 1.6 + g.rng.below(48) / 10.0;
                    const double py = y * 8.0 + 1.6 + g.rng.below(48) / 10.0;
                    if (g.built_dist(px, py) < 1.2) continue;
                    if (std::strncmp(id, "tree", 4) == 0 || std::strncmp(id, "bush", 4) == 0) g.thing(id, px, py, 1.6);
                    else {
                        const double yaw = g.any_yaw();
                        // The line and what hangs on it are two assets with one origin and one rotation: the
                        // washing moves in the wind. One line in five is bare today.
                        if (g.strew(id, px, py, yaw, 1.3) && k == 0 && std::strcmp(id, "prop_life_clothesline_bare") == 0 && hash01(x, y, 34) > 0.2) g.aside(1000 + x * 64 + y, [&] { g.set("prop_life_washing_a", px, py, yaw, 0.0); });
                    }
                }
            }
    }
    g.dice(11);
    // The market: stalls set down anyhow, the well, lamps, and the people who came for it.
    g.set("prop_life_well", 243.0, 141.5, 20, 1.6);
    const double stalls[][3] = {{231.5, 135.0, 12}, {240.5, 131.2, 352}, {251.0, 137.5, 82}, {235.5, 150.5, 168}, {247.5, 153.0, 196}, {228.6, 144.5, 100}, {258.5, 141.5, 275}};
    for (int k = 0; k < 7; ++k) {
        g.set((k & 1) != 0 ? "prop_village_market_stall_a" : "prop_village_market_stall_b", stalls[k][0], stalls[k][1], stalls[k][2], 2.2);
        double sx = 0;
        double sy = 0;
        Gen::local(stalls[k][0], stalls[k][1], stalls[k][2], 0.3, 1.6, sx, sy); // the stallholder, behind the counter
        g.set(g.someone(), sx, sy, stalls[k][2], 0.4);
    }
    g.people(241.0, 142.0, 13.0, 10.0, 17, 243.0, 141.5);
    g.people(262.0, 141.0, 4.0, 3.0, 4, 258.5, 141.5);
    g.people(245.0, 164.0, 3.0, 1.5, 3, 245.0, 160.0);          // in the nook, by Bridge Street
    g.people(239.0, 146.0, 11.0, 8.0, 9, 243.0, 141.5);
    g.people(248.0, 147.5, 3.0, 2.5, 4, 243.0, 141.5, true);     // children round the well
    g.cart("prop_life_wagon_delivery", 263.0, 147.4, 90, 2.65);   // a carrier's van in the east arm
    for (const auto& pr : {std::pair<double, double>{229.6, 136.4}, {242.4, 133.2}, {252.6, 139.6}, {233.4, 152.4}, {249.8, 155.0}, {227.0, 146.4}, {256.4, 143.6}})
        g.set(g.rng.below(3) == 0 ? "prop_life_barrels" : (g.rng.below(2) != 0 ? "prop_life_crates" : "prop_life_sacks"), pr.first, pr.second, g.any_yaw(), 0.7);
    g.set("prop_life_handcart", 254.0, 148.5, 40);
    g.set("prop_life_crates", 233.5, 133.0, 30, 0.8);
    g.set("prop_life_sacks", 249.4, 151.0, 10, 0.8);
    g.set("prop_life_barrels", 229.0, 158.4, 0, 0.8);            // outside the inn
    g.set("prop_life_barrels", 231.4, 158.8, 50, 0.8);
    g.bench(236.5, 158.9, 0, 2);
    g.people(240.0, 157.8, 2.5, 0.8, 3, 236.0, 158.0);
    g.cart("prop_life_cart_hay", 226.5, 154.0, 200, 2.55);
    g.set("prop_life_signpost", 239.6, 126.2, 0, 0.3);
    for (const auto& lp : {std::pair<double, double>{225.2, 129.4}, {254.6, 129.6}, {225.4, 158.6}, {270.6, 149.6}, {262.0, 136.8}}) g.set("prop_life_lamp_gas_a", lp.first, lp.second, 0, 0.3);
    g.put(g.rng.below(2) != 0 ? "tree_lime_a" : "tree_lime_b", 252.5, 156.5, -1, 3.2); // one old lime, off centre
    // The school, the smithy, the church, the mill house.
    g.people(284.0, 146.8, 3.4, 1.4, 8, 284.0, 151.0, true);
    g.set("person_woman_c", 280.4, 145.6, 20);
    g.set("animal_horse_c", 298.4, 155.6, 80, 1.2);   // waiting to be shod: no harness on them
    g.set("animal_horse_c", 304.4, 155.3, 110, 1.2);
    g.set("person_smith_a", 301.2, 152.9, 90);        // the smith at his anvil, at the forge's open front
    g.set("prop_life_water_trough", 297.2, 153.0, 90, 0.8);
    g.set("prop_life_woodpile", 303.2, 152.6, 0, 0.8);
    g.people(311.0, 165.0, 3.0, 1.6, 4, 312.0, 168.0);
    g.dice(12);
    // The churchyard: people on the path, a couple walking round, the sexton at work, a bench.
    g.people(300.2, 182.0, 1.0, 6.0, 3, 304.0, 182.0);
    g.people(322.6, 172.0, 1.4, 2.4, 2, 320.0, 172.0, true);
    g.set("person_man_a", 315.6, 195.4, 90, 0.4);     // a couple walking round the churchyard path
    g.set("person_woman_b", 316.8, 196.5, 92, 0.4);
    g.set("person_man_a", 323.0, 186.0, 200);
    g.set("prop_life_wheelbarrow", 324.3, 187.4, 30);
    g.bench(309.0, 198.6, 0, 2);
    g.cart("prop_life_wagon_delivery", 252.0, 262.0, 268, 2.65); // at the mill house, with sacks
    g.set("prop_life_sacks", 248.8, 259.2, 20, 0.8);
    g.set("prop_life_sacks", 249.4, 261.0, 70, 0.8);
    g.dice(13);
    // People in the streets: in twos and threes, walking.
    const double walkers[][3] = {{212.0, 148.4, 265}, {213.2, 149.4, 270}, {252.5, 180.0, 5}, {284.0, 149.0, 95}, {296.0, 157.5, 275}, {236.8, 108.0, 182}, {235.8, 109.5, 178},
                                 {244.2, 70.0, 0}, {212.5, 100.0, 180}, {260.0, 212.0, 2}, {268.0, 250.0, 185}, {267.0, 251.4, 180}, {348.0, 180.0, 0}, {186.0, 68.5, 270},
                                 {126.0, 67.0, 95}, {96.0, 68.4, 268}, {121.8, 96.0, 10}, {356.0, 282.0, 180}, {268.5, 330.0, 5}, {429.0, 172.4, 270}};
    for (int k = 0; k < 20; ++k) {
        const bool man = g.rng.below(2) != 0;
        // The two on Station Road carry their luggage to the train. The rest are plain figures,
        // who all have a walk: they stand on their road, facing the way they are going.
        static const char* const kMen[] = {"person_man_a", "person_man_b", "person_man_c"};
        static const char* const kWomen[] = {"person_woman_a", "person_woman_b", "person_woman_c"};
        g.set(k < 2 ? (k == 0 ? "person_traveller_a" : "person_traveller_b") : (man ? kMen[k % 3] : kWomen[k % 3]), walkers[k][0], walkers[k][1], walkers[k][2], 0.4);
    }
    g.cart("prop_life_cart_hay", 268.4, 300.0, 180, 2.55);       // coming down from Home Farm to the bridge
    g.cart("prop_life_wagon_delivery", 243.6, 22.0, 0, 2.65);    // on the poplar road, heading south

    // ---- 10. Farms and the mill ------------------------------------------------------------
    // Church Farm.
    g.set("haystack_a", 277.0, 85.0, 0, 2.3);
    g.set("haystack_a", 283.0, 83.0, 0, 2.3);
    g.cart("prop_life_cart_hay", 275.5, 101.0, 95, 2.55, false);
    g.set("prop_life_plough", 277.6, 107.5, 30, 0.8);
    g.set("prop_life_woodpile", 271.4, 103.4, 0, 0.8);
    g.set("prop_life_water_trough", 276.5, 96.6, 0, 0.8);
    g.set("person_man_a", 273.5, 99.5, 120);
    g.set("person_woman_a", 268.0, 101.2, 200);
    g.dice(14);
    // Meadow Farm.
    g.set("haystack_a", 37.0, 50.5, 0, 2.3);
    g.set("haystack_a", 43.0, 47.0, 0, 2.3);
    g.set("haystack_a", 31.0, 46.0, 0, 2.3);
    g.cart("prop_life_cart_hay", 56.0, 59.5, 80, 2.55);
    g.set("prop_life_plough", 49.5, 62.5, 110, 0.8);
    g.set("prop_life_woodpile", 73.4, 66.5, 90, 0.8);
    g.set("log_pile_a", 78.5, 73.5, 15, 1.2);
    g.set("prop_life_water_trough", 62.0, 62.2, 0, 0.8);
    g.set("prop_life_milk_churns", 66.5, 62.6, 0, 0.6);
    g.set("prop_life_wheelbarrow", 52.5, 57.0, 200, 0.8);
    g.set("person_man_c", 60.0, 60.5, 250);
    g.set("person_woman_b", 67.5, 61.2, 170);
    g.set("person_child_b", 69.0, 59.8, 90);
    g.dice(15);
    // Home Farm.
    g.set("haystack_a", 331.0, 366.0, 0, 2.3);
    g.set("haystack_a", 337.5, 368.5, 0, 2.3);
    g.cart("prop_life_cart_hay", 300.0, 347.5, 270, 2.55, false);
    g.set("prop_life_plough", 315.0, 350.5, 60, 0.8);
    g.set("prop_life_beehives", 291.0, 371.0, 0, 0.8);
    g.set("prop_life_water_trough", 309.0, 345.6, 0, 0.8);
    g.set("prop_life_woodpile", 302.6, 351.6, 90, 0.8);
    g.set("prop_life_milk_churns", 298.0, 351.0, 0, 0.6);
    g.set("log_pile_a", 318.0, 344.8, 100, 1.2);
    g.set("person_man_b", 304.0, 348.5, 60);
    g.set("person_woman_a", 296.5, 349.0, 140);
    g.dice(16);
    // The lane to the mill: a loaded cart on the climb, people going up and coming down, a seat at the top.
    g.cart("prop_life_cart_hay", 132.0, 90.0, 180, 2.55);
    g.set("prop_life_sacks", 133.6, 86.6, 40, 0.6);
    g.set("person_man_b", 131.2, 78.0, 180, 0.4);     // walking on the mill lane
    g.set("person_woman_c", 132.7, 79.2, 184, 0.4);
    g.set("person_woman_a", 124.5, 110.0, 4, 0.4);
    g.set("person_child_b", 125.6, 108.8, 350);
    g.set("person_man_c", 123.4, 117.0, 0, 0.4);
    g.bench(118.4, 147.0, 135, 2); // looking out over the station and the valley
    // The windmill: the miller, a customer's cart, sacks at the door.
    g.set("prop_life_sacks", 121.4, 127.0, 0, 0.6);
    g.set("prop_life_sacks", 122.6, 129.0, 60, 0.6);
    g.cart("prop_life_cart_hay", 124.0, 121.0, 20, 2.55);
    g.set("person_man_a", 121.0, 124.6, 300);

    g.dice(17);
    // ---- 11. Fields ----------------------------------------------------------------------
    // Furlongs of strips first, large and plain far from the village, narrow near it; then
    // the parcels with a story laid over them, which is where the odd corners come from.
    g.furlong(33, 0, 47, 5, true, 2, 4);     // south of the line
    g.furlong(11, 0, 28, 6, false, 2, 3);    // the south-west, across the slope
    g.furlong(0, 0, 9, 4, true, 3, 4);       // Meadow Farm's arable
    g.furlong(49, 0, 63, 13, false, 3, 5);   // the big fields of the south-east
    g.furlong(54, 14, 63, 19, true, 3, 4);
    g.furlong(36, 8, 47, 16, true, 1, 2);    // the old strips behind Church Farm
    g.furlong(32, 5, 35, 10, false, 1, 1);
    g.furlong(34, 20, 36, 23, true, 1, 1);   // allotment strips behind High Street
    g.furlong(44, 20, 50, 27, false, 2, 3);  // between Ford Lane and the river
    g.furlong(34, 25, 42, 33, true, 1, 2);   // the closes running down from the village to the river
    g.furlong(24, 24, 29, 30, false, 1, 2);  // and behind Pond Lane, above the pond
    g.furlong(0, 15, 10, 28, false, 2, 4);   // the west
    g.furlong(10, 9, 15, 14, true, 2, 3);
    g.furlong(25, 43, 36, 50, false, 2, 3);  // Home Farm's fields, across the valley side
    g.furlong(41, 41, 51, 48, true, 2, 3);
    g.furlong(14, 46, 23, 51, true, 2, 4);   // above Pond Wood
    g.furlong(56, 27, 63, 33, false, 2, 3);  // under East Hill
    g.furlong(55, 43, 63, 50, true, 3, 4);
    g.furlong(0, 30, 5, 41, false, 3, 4);    // the far west, by the river
    // Fields cut on the slant. Old tracks, a parish boundary, the railway: not every boundary
    // squares with its neighbours, and from the camera these run straight up or across the frame.
    g.enclosed[g.slant(53, 0, 63, 8, false, 9, Ground::FieldCereal, 1)] = "hedge_8m_a";       // the south-east corner
    g.enclosed[g.slant(46, 0, 58, 13, true, -6, Ground::FieldCereal, 2)] = "hedge_8m_b";      // parallel to the line where it leaves the ridge cutting
    g.enclosed[g.slant(54, 14, 63, 19, true, 3, Ground::FieldRapeseed, 0)] = "hedge_8m_a";    // east of the line
    g.enclosed[g.slant(33, 0, 47, 5, true, 6, Ground::FieldPloughed, 0)] = "prop_rail_fence_8m";      // south of the line
    g.enclosed[g.slant(0, 15, 10, 27, false, 12, Ground::Pasture, 0)] = "hedge_8m_a";         // the west
    g.enclosed[g.slant(11, 0, 22, 6, true, 4, Ground::FieldCereal, 0)] = "hedge_8m_b";        // the south-west
    g.enclosed[g.slant(26, 44, 36, 50, false, 9, Ground::FieldRoots, 0)] = "hedge_8m_a";      // Home Farm's top fields
    g.enclosed[g.slant(42, 41, 51, 48, true, 2, Ground::Meadow, 0)] = "hedge_8m_a";           // towards the ford
    g.enclosed[g.slant(55, 43, 63, 50, false, 8, Ground::FieldCereal, 1)] = "prop_village_wall_stone_8m";     // the north-east
    g.enclosed[g.slant(0, 30, 5, 41, true, -5, Ground::FieldPloughed, 0)] = "hedge_8m_b";     // the far west
    g.enclosed[g.slant(56, 27, 63, 33, false, 7, Ground::FieldRoots, 0)] = "hedge_8m_a";      // under East Hill
    g.enclosed[g.slant(14, 46, 23, 51, false, 8, Ground::FieldCereal, 0)] = "hedge_8m_a";     // above Pond Wood
    // The cow pasture between the knoll and the pond: railed, with a trough and a big oak.
    g.enclosed[g.parcel(12, 22, 20, 31, Ground::Pasture, 0, 0)] = "prop_rail_fence_8m";       // down to the water: the cows drink from the pond
    g.parcel(17, 28, 20, 30, Ground::Meadow, 0, 0);              // an L of hay meadow down to the water
    g.parcel(20, 29, 21, 31, Ground::Meadow, 0, 0);
    g.dice(18);
    // The glebe: the church's pasture, walled, with the vicar's horses.
    g.enclosed[g.parcel(41, 22, 42, 25, Ground::Pasture, 0, 0)] = "prop_village_wall_stone_8m";
    g.dice(19);
    // Sheep walks: East Hill, and the ridge the line cuts through.
    g.enclosed[g.parcel(56, 34, 63, 42, Ground::Pasture, 0, 0)] = "prop_village_wall_stone_8m";
    g.enclosed[g.parcel(46, 9, 51, 13, Ground::Pasture, 0, 0)] = "prop_village_wall_stone_8m";
    g.parcel(50, 13, 52, 15, Ground::Pasture, 0, 0);             // ... an odd corner of it the railway cut off
    g.enclosed[g.parcel(13, 54, 22, 59, Ground::Pasture, 0, 0)] = "prop_village_wall_stone_8m"; // the high pasture
    // Home Farm's paddock and the hay meadows on the flood plain.
    g.enclosed[g.parcel(34, 44, 35, 46, Ground::Pasture, 0, 0)] = "prop_rail_fence_8m";
    g.parcel(35, 38, 40, 41, Ground::Meadow, 0, 0);
    g.parcel(45, 41, 47, 43, Ground::Meadow, 0, 0);
    g.parcel(50, 29, 51, 35, Ground::Meadow, 0, 0);              // the strip between the river and the line
    // The orchard: an old irregular enclosure west of Home Farm (the trees come below).
    const auto in_orchard = [](double cx, double cy) { return d_ellipse(cx, cy, 30.4, 44.3, 3.4, 2.5) + 0.9 * fbm(cx / 2.4, cy / 2.4, 60) < 0.0; };
    {
        const int id = ++g.parcels;
        for (int y = 40; y <= 48; ++y)
            for (int x = 25; x <= 35; ++x)
                if (in_orchard(x + 0.5, y + 0.5) && g.soft(x, y) && g.tdist(x * 8.0 + 4, y * 8.0 + 4) > 6.6) {
                    g.ground(x, y, x, y, Ground::Meadow, static_cast<int>(g.rng.below(16)) << 4);
                    g.fid[x][y] = id;
                }
        g.enclosed[id] = "hedge_8m_b";
    }
    g.dice(20);
    // Small orchards behind the houses and the farms: each a hedged close of rough grass.
    for (const auto& oc : kCloses) g.enclosed[g.parcel(oc[0], oc[1], oc[2], oc[3], Ground::Meadow, 0, 0)] = "hedge_8m_a";
    g.dice(21);
    // Lanes in the open country run between hedges for a stretch, then are open, then walled.
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            if (!Gen::is_road(g.ground_at(x, y)) || g.w.map.tile(x, y).track != 0) continue;
            for (int e = 0; e < 4; ++e) {
                const int nx = x + kEdgeDx[e];
                const int ny = y + kEdgeDy[e];
                if (!g.soft(nx, ny) || g.ground_at(nx, ny) == Ground::Garden || g.ground_at(nx, ny) == Ground::ForestFloor) continue;
                const double pick = hash01((x + y) / 6, (x - y + 64) / 6 + 100 * (e & 1), 79);
                g.want_edge(pick < 0.5 ? "hedge_8m_a" : (pick < 0.62 ? "prop_village_wall_stone_8m" : nullptr), x * 2 + 1 + kEdgeDx[e], y * 2 + 1 + kEdgeDy[e]);
            }
        }
    g.field_boundaries();
    g.lay_boundaries();
    g.dice(22);
    // Haystacks in the hay meadows, a scarecrow in the roots, a ploughman at work.
    for (const auto& st : {std::pair<double, double>{150.0, 232.0}, {158.0, 238.5}, {166.5, 244.0}, {292.0, 316.0}, {300.5, 322.5}, {312.0, 312.0}, {366.0, 334.0}, {404.0, 252.0}, {407.5, 268.0}})
        g.strew("haystack_a", st.first, st.second, 0, 2.3);
    for (int tries = 0, made = 0; tries < 400 && made < 3; ++tries) {
        const int x = 2 + static_cast<int>(g.rng.below(kW - 4));
        const int y = 2 + static_cast<int>(g.rng.below(kH - 4));
        if (g.ground_at(x, y) == Ground::FieldRoots && g.strew("prop_life_scarecrow", x * 8.0 + 4, y * 8.0 + 4, g.any_yaw(), 0.5)) ++made;
    }
    for (int tries = 0, made = 0; tries < 600 && made < 2; ++tries) {
        const int x = 2 + static_cast<int>(g.rng.below(kW - 4));
        const int y = 2 + static_cast<int>(g.rng.below(kH - 4));
        if (g.ground_at(x, y) != Ground::FieldPloughed || g.ground_at(x, y + 1) != Ground::FieldPloughed) continue;
        const double px = x * 8.0 + 4;
        const double py = y * 8.0 + 6;
        if (!g.strew("prop_life_plough", px, py, 0, 0.8)) continue;
        g.strew("animal_horse_a", px, py - 2.6, 0, 1.2);
        g.strew("person_man_a", px + 0.2, py + 1.4, 0, 0.4);
        // Rooks in the fresh furrows behind him (perched: their origin is under their feet).
        g.aside(40 + made, [&] { g.scatter("animal_rook_a", px + 0.4, py + 6.5, 3.4, 3.6, 4); });
        ++made;
    }
    // Mowers in the hay, in echelon: each a swath behind the man in front and to his left, both
    // facing the way they mow. They take the draws of the haymakers who stood here; a second
    // pair of those was asked for in the river and never stood, so its draws are spent as
    // before, and two mowers for the meadow above the ford are posted after the trees.
    const double mowers[][3] = {{154.0, 238.0, 225}, {154.3, 234.9, 225}};
    for (int k = 0; k < 4; ++k) {
        (void)g.any_yaw();
        (void)g.someone();
        if (k < 2) g.post("person_mower_a", mowers[k][0], mowers[k][1], mowers[k][2]);
    }

    // ---- 12. Trees --------------------------------------------------------------------------
    // The film's sight lines (docs/core/hollowbrook.md, the shot list): no tall tree may stand
    // where it would hide the viaduct's west flank from across the pond, the platforms and the
    // yard from the south-west, the windmill, the market place, or a train from the camera.
    const auto keep_open = [&](double x, double y) {
        const double tx = x / 8.0;
        const double ty = y / 8.0;
        if (tx > 13.0 && tx < 25.6 && ty > 24.2 + 0.38 * (tx - 15.0) && ty < 27.0 + 1.6 * (tx - 15.0) && ty < 42.0) return true; // the viaduct, from the south-west shore
        if (tx > 15.0 && tx < 23.6 && ty > 6.5 && ty < 28.5) return true;                                                      // the station and the goods yard
        if (std::hypot(tx - 14.0, ty - 17.0) < 6.5) return true;                                                               // the windmill on its knoll
        if (tx > 26.5 && tx < 34.5 && ty > 15.0 && ty < 21.2) return true;                                                     // the market place
        if (tx > 12.5 && tx < 25.6 && ty > 31.0 && ty < 41.4) return true;                                                     // the pond and its north shore: the viaduct seen from the west, low over the water
        return g.in_front(x, y);
    };
    const auto tree = [&](const char* id, double x, double y, double overlap, double track_clear = 6.0) {
        if (keep_open(x, y)) return false;
        return g.thing(id, x, y, g.rad(id), -1, overlap, track_clear);
    };
    const auto scrub = [&](double x, double y) {
        const u32 k = g.rng.below(5);
        return g.thing(k < 2 ? "bush_a" : (k < 3 ? "bush_b" : "bush_c"), x, y, 1.3, -1, 0.9, 4.6);
    };
    g.dice(23);
    // The broadleaves of the valley: oak before everything, then lime, beech and birch.
    const auto valley_tree = [&]() {
        static const char* const k[] = {"tree_oak_a", "tree_oak_b", "tree_oak_c", "tree_oak_b", "tree_lime_a", "tree_lime_b", "tree_beech_a", "tree_birch_a", "tree_birch_b", "tree_oak_a", "tree_birch_b", "tree_lime_a"};
        return k[g.rng.below(12)];
    };
    g.dice(24);
    // Most of what grows along a hedge, a bank or a lane is small: birch and thorn. The big
    // trees are the accents. (An oak's crown is 16 m across: a thousand of them would roof the valley.)
    const auto lesser_tree = [&]() { return g.rng.below(2) != 0 ? "tree_birch_a" : "tree_birch_b"; };
    const auto open_ground = [&](double x, double y) { // rough grass, meadow or pasture: not a crop, a garden or a road
        if (x < 0 || y < 0 || x >= kW * 8 || y >= kH * 8) return false;
        const Ground gr = g.ground_at(static_cast<int>(x / 8), static_cast<int>(y / 8));
        return gr == Ground::Grass || gr == Ground::Meadow || gr == Ground::Pasture || gr == Ground::Sand;
    };
    g.dice(25);
    // The poplar avenue along South Street, on both sides of the line.
    for (double y = 3.0; y < 72.0; y += 9.5) {
        if (y > 22.0 && y < 46.0) continue; // the railway
        tree("tree_poplar_a", 244.0 - 5.6, y + 1.5, 1.0, 5.0);
        tree("tree_poplar_b", 244.0 + 5.6, y - 1.5, 1.0, 5.0);
    }
    for (double x = 432.0; x < 506.0; x += 8.5) tree(g.rng.below(2) != 0 ? "tree_poplar_a" : "tree_poplar_b", x + g.rng.below(20) / 10.0, 180.6 + g.rng.below(10) / 10.0, 1.0, 5.0); // along the east lane
    for (double y = 300.0; y < 344.0; y += 7.5) tree(g.rng.below(2) != 0 ? "tree_poplar_a" : "tree_poplar_b", 36.0 + g.rng.below(20) / 10.0, y, 1.0, 5.0);                    // a windbreak by the upper river
    // The orchard: old trees in rows that have drifted, with gaps where some have died.
    for (int row = 0; row < 14; ++row)
        for (int col = 0; col < 18; ++col) {
            const double x = 25 * 8.0 + col * 5.6 + ((row & 1) != 0 ? 2.8 : 0.0) + (static_cast<int>(g.rng.below(100)) - 50) / 55.0;
            const double y = 40 * 8.0 + row * 5.3 + col * 0.35 + (static_cast<int>(g.rng.below(100)) - 50) / 55.0;
            if (!in_orchard(x / 8.0, y / 8.0) || g.rng.below(7) == 0) continue;
            g.thing(g.rng.below(3) == 0 ? "tree_apple_b" : "tree_apple_a", x, y, 2.3, -1, 0.9);
        }
    g.dice(26);
    // The village's trees. Apple trees in most gardens, a birch or something bigger in some;
    // small orchards in the closes behind; old trees round the church.
    for (int y = 5; y <= 33; ++y)
        for (int x = 23; x <= 44; ++x) {
            if (g.ground_at(x, y) != Ground::Garden) continue;
                g.sync(26, x, y);
            const double pick = hash01(x, y, 110);
            const int apples = pick < 0.3 ? 0 : (pick < 0.75 ? 1 : 2);
            for (int k = 0; k < apples; ++k) g.thing(g.rng.below(3) == 0 ? "tree_apple_b" : "tree_apple_a", x * 8.0 + 1.5 + g.rng.below(50) / 10.0, y * 8.0 + 1.5 + g.rng.below(50) / 10.0, 2.0, -1, 0.9);
            if (hash01(x, y, 111) < 0.3) {
                const char* id = hash01(x, y, 112) < 0.6 ? (hash01(x, y, 113) < 0.5 ? "tree_birch_a" : "tree_birch_b") : valley_tree();
                tree(id, x * 8.0 + 1.0 + g.rng.below(60) / 10.0, y * 8.0 + 1.0 + g.rng.below(60) / 10.0, 0.6);
            }
        }
    for (const auto& oc : kCloses)
        for (double y = oc[1] * 8.0 + 2.6; y < (oc[3] + 1) * 8.0 - 1.5; y += 5.0)
            for (double x = oc[0] * 8.0 + 2.4 + (static_cast<int>(y) % 2) * 1.6; x < (oc[2] + 1) * 8.0 - 1.5; x += 5.3) {
                if (g.rng.below(8) == 0) continue; // one has died
                g.thing(g.rng.below(3) == 0 ? "tree_apple_b" : "tree_apple_a", x + (static_cast<int>(g.rng.below(100)) - 50) / 60.0, y + (static_cast<int>(g.rng.below(100)) - 50) / 60.0, 2.2, -1, 0.9);
            }
    g.dice(27);
    // Willows and bushes on the banks, reeds and lily pads at the water's edge: thick in the
    // backwater and round the pond, thin along the fast water.
    for (int y = 1; y < kH - 1; ++y) {
        g.sync(27, y, 0);
        for (int x = 1; x < kW - 1; ++x) {
            const bool wet = g.ground_at(x, y) == Ground::Water;
            bool other = false;
            for (int e = 0; e < 4; ++e) other = other || (g.ground_at(x + kEdgeDx[e], y + kEdgeDy[e]) == Ground::Water) != wet;
            if (!other) continue;
            if (y >= 31 && y <= 40) g.sync(61, x, y); // the rows of the weir: tile by tile, so that clearing its pool re-rolls nothing downstream
            // Nothing grows on the weir, in its fall or in the fast water below it: reeds stand in slack water.
            if (wet && x >= 28 && x <= 31 && y >= 32 && y <= 39) continue;
            const bool quiet = x < 24 || (x > 45 && x < 51) || d_pool(x + 0.5, y + 0.5) < 1.5; // the pond, the backwater, the slow reach
            const double lush = 0.5 + fbm(x / 5.0, y / 5.0, 73) + (quiet ? 0.25 : -0.1);
            const double pick = hash01(x, y, 70);
            const double px = x * 8.0 + 1.0 + 6.0 * hash01(x, y, 71);
            const double py = y * 8.0 + 1.0 + 6.0 * hash01(x, y, 72);
            if (wet) {
                if (pick < 0.55 * lush) {
                    const int n = 3 + static_cast<int>(hash01(x, y, 74) * 5);
                    for (int k = 0; k < n; ++k) g.afloat("reeds_clump_a", px + 3.2 * (hash01(x + k, y, 81) - 0.5), py + 3.2 * (hash01(x, y + k, 82) - 0.5), 0.5);
                } else if (pick > 0.9 && quiet) g.afloat("lily_pads_a", px, py, 0.8);
            } else if (pick < 0.30 * lush) {
                tree(pick < 0.15 * lush ? "tree_willow_a" : "tree_willow_b", px, py, 0.6, 9.0);
            } else if (pick < 0.55 * lush) {
                g.thing(pick < 0.42 * lush ? "bush_a" : "bush_c", px, py, 1.3);
            }
        }
    }
    for (const auto& b : {std::pair<double, double>{122.0, 297.0}, {125.5, 299.6}, {121.0, 300.4}}) scrub(b.first, b.second); // the island keeps low: the viaduct is seen over it
    // On the water: a jetty with boats below the village, a punt out on the pond, ducks in flotillas.
    g.afloat("prop_life_jetty", 172.5, 261.5, 1.0, 2);
    g.afloat("prop_life_rowboat", 175.2, 263.4, 1.2, 0);
    g.afloat("prop_life_rowboat", 169.4, 264.0, 1.2, 1);
    g.place_yaw("prop_life_punt", 181.0, 282.0, 25, 2.2);   // out in front of the viaduct
    g.place_yaw("prop_life_rowboat", 143.0, 303.0, 290, 1.2);
    for (const auto& d : {std::pair<double, double>{160.0, 268.0}, {162.4, 269.2}, {164.0, 266.6}, {165.6, 269.8}, {167.0, 267.4}, {98.0, 262.0}, {99.8, 263.4}, {101.5, 261.5},
                          {58.0, 103.0}, {59.6, 104.6}, {60.8, 102.2}, {57.0, 105.4}, {372.0, 254.0}, {374.2, 255.6}, {375.6, 252.8}, {377.0, 256.2}, {131.0, 270.0}, {133.0, 271.2}})
        g.place_yaw("animal_duck_a", d.first, d.second, g.any_yaw(), 0.3);
    for (const auto& d : {std::pair<double, double>{188.0, 272.0}, {189.6, 273.4}, {191.2, 271.0}, {186.4, 274.6}, {193.0, 274.2}, {184.0, 270.4}}) g.place_yaw("animal_duck_a", d.first, d.second, g.any_yaw(), 0.3);
    g.ghost = true; // (the three anglers stand by their floats now, section 13b; these keep the draws and the room of the first three)
    g.ashore("person_angler_a", 186.0, 262.0);  // fishing below the embankment, the viaduct over his shoulder
    g.ghost = false;
    g.ashore("person_man_a", 154.0, 258.0);
    g.ashore("person_child_b", 156.0, 258.6);
    g.dice(28);
    // The cows come down to drink where the pasture meets the pond.
    for (const auto& cw : {std::pair<double, double>{112.0, 251.0}, {117.5, 252.0}, {123.0, 251.5}, {128.0, 252.5}, {133.5, 251.0}})
        g.ashore(g.rng.below(2) != 0 ? "animal_cow_a_brown" : (g.rng.below(2) != 0 ? "animal_cow_b" : "animal_cow_c"), cw.first, cw.second);
    g.ashore("person_man_c", 172.3, 258.6);  // at the jetty
    g.ashore("person_child_a", 174.6, 258.0);
    g.ghost = true;
    g.ashore("person_angler_a", 72.0, 102.0);   // the angler at the field pond
    g.ashore("person_angler_a", 404.0, 262.0);  // and one on the slow reach
    g.ghost = false;
    // The weir (weir_a: an 8 m module, crest along its X, the fall towards its -Y, origin on the
    // crest at the upper water level). The crest is corner column 29, x = 232 m, level with the
    // pond from y = 264 to y = 312: four modules across the tail water (y 272..304) and a bank
    // end in the slot at either side. Rotation 1 turns the fall to the east. They stand 0.1 m
    // upstream of the crest line, in the pond's own tiles, so that they take the pond's level.
    g.side_stream(4);
    for (int k = 0; k < 4; ++k) g.put("weir_a", kWeirX * 8.0 - 0.1, 276.0 + k * 8.0, 1, 0.0);
    g.put("weir_end_a", kWeirX * 8.0 - 0.1, 308.0, 1, 0.0);   // the +X end: the north bank
    g.put("weir_end_a_m", kWeirX * 8.0 - 0.1, 268.0, 1, 0.0); // its mirror: the south bank
    // What the river has left below it lies at the sides, out of the fast water: a gravel bar
    // on either bank where the pool narrows (section 6) and three low stones on them, on dry
    // ground. (A stone set on a water tile stands on the surface: nine boulders did, like blocks.)
    {
        const double bar[][3] = {{251.4, 277.2, 0}, {253.2, 278.5, 2}, {252.2, 299.0, 1}}; // x, y, which low stone
        for (const auto& rk : bar)
            if (g.strew(Gen::stone_id(0, static_cast<int>(rk[2])), rk[0], rk[1], g.any_yaw(), 0.3)) g.stones.push_back({rk[0], rk[1], 0, static_cast<int>(rk[2])});
    }
    g.resume(0xbade4079d3f44fd8ull, 0xcde8f651008bb7cdull, 0x23e02fedfbb130bdull, 0xeadb9b575a8cb8c2ull);
    g.dice(29);
    // The first set's stepping stones and outcrops stood here: 45 stones, half of them the 3 m
    // monolith (ten in a row made a wall across the ford). They are ghosts now: each draws what
    // it drew and keeps its half metre of room, so every tree stands where it stood. The stones
    // themselves are laid at the end (section 13b), by Gen::stone.
    g.ghost = true;
    for (double y = 37.0 * 8.0 + 3.0; y < 41.0 * 8.0 - 3.0; y += 1.25) g.place_yaw(g.rng.below(2) != 0 ? "rock_a" : "rock_c", 352.9 + (static_cast<int>(g.rng.below(100)) - 50) / 160.0, y, g.any_yaw(), 0.3);
    g.ghost = false;
    g.set("person_child_b", 354.4, 312.2, 0);  // a boy wading beside the stepping stones
    g.ghost = true;
    for (const auto& rk : {std::pair<double, double>{392.0, 96.0}, {396.5, 99.0}, {470.0, 300.0}, {474.0, 297.0}, {96.0, 150.0}, {356.0, 428.0}, {360.5, 431.0}, {32.0, 420.0}})
        for (int k = 0; k < 4; ++k) g.strew(k == 0 ? "rock_b" : (k == 1 ? "rock_a" : "rock_c"), rk.first + g.rng.below(40) / 10.0, rk.second + g.rng.below(40) / 10.0, g.any_yaw(), 0.5);
    g.ghost = false;

    g.dice(30);
    // The woods. Conifers on the high ground, broadleaf in the valley, in stands of one kind
    // that run into each other; close and dark in the middle, open with birch and scrub at the edge.
    const char* const kBroad[] = {"tree_oak_a", "tree_oak_b", "tree_oak_c", "tree_beech_a", "tree_lime_a", "tree_birch_a", "tree_birch_b"};
    for (double y = 2.0; y < kH * 8.0 - 2.0; y += 3.4) {
        g.sync(30, static_cast<int>(std::lround(y * 1000)), 0);
        for (double x = 2.0; x < kW * 8.0 - 2.0; x += 3.4) {
            const int tx = static_cast<int>(x / 8);
            const int ty = static_cast<int>(y / 8);
            if (g.ground_at(tx, ty) != Ground::ForestFloor) continue;
            bool margin = false; // next to open land: the edge of the wood
            for (int my = ty - 1; my <= ty + 1 && !margin; ++my)
                for (int mx = tx - 1; mx <= tx + 1; ++mx)
                    if (g.w.map.has_tile(mx, my) && g.ground_at(mx, my) != Ground::ForestFloor && g.ground_at(mx, my) != Ground::Water) margin = true;
            const int kx = static_cast<int>(x * 10);
            const int ky = static_cast<int>(y * 10);
            const double jx = x + (hash01(kx, ky, 50) - 0.5) * 3.4;
            const double jy = y + (hash01(kx, ky, 51) - 0.5) * 3.4;
            const double pick = hash01(kx, ky, 52);
            int open = 0; // how much open land is next to this tile
            for (int e = 0; e < 4; ++e) open += g.w.map.has_tile(tx + kEdgeDx[e], ty + kEdgeDy[e]) && g.ground_at(tx + kEdgeDx[e], ty + kEdgeDy[e]) != Ground::ForestFloor ? 1 : 0;
            if (fbm(x / 22.0, y / 22.0, 53) + 0.3 * pick < -0.16) continue;      // glades
            if (open > 0 && pick > 0.62) {                                        // the ragged edge: gaps and scrub
                if (pick > 0.8) g.thing(pick > 0.9 ? "bush_a" : "bush_b", jx, jy, 1.3);
                continue;
            }
            const double high = smooth((natural(x / 8.0, y / 8.0) - 14.5) / 4.0); // conifers take over with height
            const double stand = fbm(x / 34.0, y / 34.0, 54);                     // which kind grows here
            // Along the edge broadleaves hold their own even on the high ground: oak, beech and birch
            // in front of the dark conifers.
            const bool conifer = pick * 0.5 + hash01(kx, ky, 55) * 0.5 < high * (margin ? 0.5 : 1.0);
            const char* id = nullptr;
            if (conifer) {
                if (open > 0 && pick < 0.35) id = "tree_pine_a";
                else id = stand > 0.12 ? "tree_pine_a" : (stand > 0.0 ? "tree_spruce_c" : (stand > -0.1 ? "tree_spruce_b" : "tree_spruce_a"));
                if (hash01(kx, ky, 56) < 0.12) id = hash01(kx, ky, 57) < 0.5 ? "tree_spruce_b" : "tree_pine_a"; // strays
            } else {
                const double s2 = fbm(x / 20.0, y / 20.0, 58);
                id = open > 0 && pick < 0.3 ? (pick < 0.15 ? "tree_birch_a" : "tree_birch_b") : (s2 > 0.1 ? "tree_beech_a" : (s2 > -0.02 ? kBroad[g.rng.below(3)] : (s2 > -0.12 ? "tree_lime_a" : kBroad[g.rng.below(7)])));
            }
            tree(id, jx, jy, conifer ? (open > 0 ? 0.48 : 0.34) : 0.33, 5.5);
        }
    }
    g.dice(31);
    // Copses and clumps in the open country, each with its own character.
    struct Copse {
        double x, y, r;
        int n;
        int kinds; // how many of kBroad to draw from (3: oaks only)
    };
    const Copse copses[] = {
        {226.0, 246.0, 12.0, 7, 7},  // behind the embankment, between the S-bend and Pond Lane (the pond side stays open)
        {96.0, 196.0, 12.0, 4, 3},   // oaks in the cow pasture: shade for the herd
        {352.0, 228.0, 10.0, 3, 5},  // behind the glebe
        {404.0, 300.0, 14.0, 5, 7},  // the bank of the slow reach
        {372.0, 388.0, 12.0, 4, 5},  // above Home Farm
        {300.0, 34.0, 9.0, 3, 5},    // south of the crossing
        {466.0, 206.0, 12.0, 4, 7},  // by the river bridge
        {38.0, 124.0, 14.0, 5, 7},   // round the field pond
        {196.0, 372.0, 12.0, 4, 5},  // the north bank at the viaduct's end
        {88.0, 300.0, 9.0, 3, 7},    // the head of the backwater
        {420.0, 60.0, 9.0, 3, 3},    // on the ridge
        {150.0, 30.0, 10.0, 3, 5},
        // Spinneys: small woods of their own, mostly on ground too awkward to plough.
        {452.0, 128.0, 17.0, 15, 7}, // Fox Covert, east of the ridge
        {58.0, 150.0, 14.0, 10, 5},  // west of the mill
        {296.0, 318.0, 13.0, 10, 7}, // the north bank by the stone bridge
        {468.0, 38.0, 15.0, 12, 3},  // an oak clump in the big fields
        {30.0, 276.0, 15.0, 12, 7},  // by the river in the far west
        {376.0, 356.0, 13.0, 10, 5}, // above the ford
        {84.0, 18.0, 13.0, 9, 5},
        {330.0, 22.0, 12.0, 9, 7},
        {492.0, 240.0, 14.0, 11, 7}, // under East Hill
        {232.0, 316.0, 11.0, 8, 7},  // the north bank below the weir
        {170.0, 404.0, 13.0, 10, 5}, // above the viaduct's north end, west of the line
        {406.0, 420.0, 12.0, 9, 5},  // by the tunnel's east mouth
        {500.0, 392.0, 14.0, 11, 7},
        {60.0, 232.0, 12.0, 8, 3},   // oaks by the backwater
        {276.0, 60.0, 10.0, 7, 5},   // between the village and the south line
        {388.0, 180.0, 11.0, 8, 7},  // on the east lane
    };
    for (const Copse& c : copses) {
        g.sync(31, static_cast<int>(&c - copses), 0);
        int made = 0;
        for (int tries = 0; tries < c.n * 40 && made < c.n; ++tries) {
            const double a = g.rng.below(6283) / 1000.0;
            const double d = c.r * std::sqrt(g.rng.below(1000) / 1000.0);
            if (tree(kBroad[g.rng.below(static_cast<u32>(c.kinds))], c.x + std::cos(a) * d, c.y + std::sin(a) * d, 0.55)) ++made;
        }
        for (int k = 0; k < c.n; ++k) g.thing(k % 2 != 0 ? "bush_a" : "bush_c", c.x + (g.rng.below(200) / 100.0 - 1.0) * (c.r + 3), c.y + (g.rng.below(200) / 100.0 - 1.0) * (c.r + 3), 1.3);
    }
    g.dice(32);
    // A shelter belt of pines on the weather side of Meadow Farm.
    for (double y = 44.0; y < 84.0; y += 5.6) tree(g.rng.below(4) == 0 ? "tree_birch_b" : "tree_pine_a", 30.0 + g.rng.below(20) / 10.0, y, 0.7);
    g.dice(33);
    // Old single trees: in the churchyard, on the forecourt, out in the fields.
    for (const auto& st : {std::pair<double, double>{300.5, 186.0}, {326.0, 172.5}, {199.5, 131.0}, {285.0, 124.0}, {226.0, 178.0}, {64.0, 232.0}, {396.0, 30.0}, {480.0, 60.0},
                           {326.0, 392.0}, {236.0, 404.0}, {458.0, 350.0}, {24.0, 300.0}, {120.0, 40.0}, {360.0, 140.0}, {500.0, 140.0}, {110.0, 108.0}})
        tree(kBroad[g.rng.below(5)], st.first, st.second, 1.0, 9.0);
    g.dice(34);
    // Trees in the hedgerows: a line of them for a stretch, then bare hedge, then scrub.
    for (const Gen::HedgePt& hp : g.hedge_pts) {
        g.sync(34, static_cast<int>(std::lround(hp.x * 1000)), static_cast<int>(std::lround(hp.y * 1000)));
        const double stretch = fbm(hp.x / 36.0, hp.y / 36.0, 230) + 0.3 * fbm(hp.x / 11.0, hp.y / 11.0, 231);
        const double want = 0.3 + 0.65 * smooth((stretch + 0.16) / 0.26);
        const double pick = g.rng.below(1000) / 1000.0;
        if (pick > want) continue;
        const double off = (g.rng.below(2) != 0 ? 1.0 : -1.0) * (0.3 + g.rng.below(8) / 10.0);
        const double along = (static_cast<int>(g.rng.below(60)) - 30) / 10.0;
        const double px = hp.x + hp.ux * along - hp.uy * off;
        const double py = hp.y + hp.uy * along + hp.ux * off;
        if (pick < want * 0.38 && !keep_open(px, py)) {
            const char* id = g.rng.below(5) < 2 ? kBroad[g.rng.below(3)] : (g.rng.below(2) != 0 ? lesser_tree() : valley_tree());
            g.thing(id, px, py, g.rad(id) * 0.6, -1, 1.0, 9.0);
        } else {
            scrub(px, py);
            if (g.rng.below(5) < 3) scrub(hp.x - hp.ux * (1.0 + g.rng.below(25) / 10.0) + hp.uy * off, hp.y - hp.uy * (1.0 + g.rng.below(25) / 10.0) - hp.ux * off);
        }
    }
    g.dice(35);
    // Copses where field corners meet: the plough never reached them.
    for (const std::pair<double, double>& node : g.field_nodes) {
        g.sync(35, static_cast<int>(std::lround(node.first * 1000)), static_cast<int>(std::lround(node.second * 1000)));
        if (node.first > 23 * 8.0 && node.first < 44 * 8.0 && node.second > 8 * 8.0 && node.second < 30 * 8.0) continue; // garden corners are not field corners
        const double pick = hash01(static_cast<int>(node.first), static_cast<int>(node.second), 97);
        if (pick > 0.46) continue;
        const int n = 3 + static_cast<int>(g.rng.below(5));
        const double r = 5.0 + g.rng.below(6);
        for (int k = 0, made = 0; k < n * 12 && made < n; ++k) {
            const double a = g.rng.below(6283) / 1000.0;
            const double d = r * std::sqrt(g.rng.below(1000) / 1000.0);
            if (tree(pick < 0.1 ? kBroad[g.rng.below(3)] : (g.rng.below(5) < 2 ? lesser_tree() : valley_tree()), node.first + std::cos(a) * d, node.second + std::sin(a) * d, 0.5, 9.0)) ++made;
        }
        for (int k = 0; k < n + 3; ++k) scrub(node.first + (g.rng.below(200) / 100.0 - 1.0) * (r + 2), node.second + (g.rng.below(200) / 100.0 - 1.0) * (r + 2));
    }
    g.dice(36);
    // The river's trees: a belt of willow, birch and oak on both banks, thick for a stretch and
    // then open to the meadow, with scrub under it. Never a row at even spacing.
    for (double y = 3.0; y < kH * 8.0 - 3.0; y += 3.7) {
        g.sync(36, static_cast<int>(std::lround(y * 1000)), 0);
        for (double x = 3.0; x < kW * 8.0 - 3.0; x += 3.7) {
            const int kx = static_cast<int>(x * 10);
            const int ky = static_cast<int>(y * 10);
            const double jx = x + (hash01(kx, ky, 90) - 0.5) * 3.4;
            const double jy = y + (hash01(kx, ky, 91) - 0.5) * 3.4;
            const double dw = g.hard_dist(jx, jy, true); // metres from the nearest water tile
            if (dw < 1.6 || dw > 16.0) continue;
            // On rough ground the belt is up to 16 m deep; beside a crop it is the bank and no more.
            if (!open_ground(jx, jy) && (dw > 7.5 || !g.soft(static_cast<int>(jx / 8), static_cast<int>(jy / 8)) || g.ground_at(static_cast<int>(jx / 8), static_cast<int>(jy / 8)) == Ground::Garden)) continue;
            const double belt = fbm(jx / 52.0, jy / 52.0, 210) + 0.45 * fbm(jx / 17.0, jy / 17.0, 211);
            if (hash01(kx, ky, 92) > (dw < 7.5 ? 1.0 : 0.6) * smooth((belt + 0.26) / 0.2)) continue;
            if (y > 250.0 && y < 330.0) g.sync(62, kx, ky); // and the belt beside it, tree by tree
            const double kind = hash01(kx, ky, 93);
            if (keep_open(jx, jy)) {
                if (kind < 0.5 && fbm(jx / 6.0, jy / 6.0, 212) > 0.16) scrub(jx, jy); // where the view must stay open: a few clumps of thorn, no more
            } else if (kind < 0.3) {
                scrub(jx, jy);
            } else if (dw < 6.5) {
                tree(kind < 0.6 ? "tree_willow_a" : (kind < 0.76 ? "tree_willow_b" : (kind < 0.93 ? lesser_tree() : valley_tree())), jx, jy, 0.4, 9.0);
            } else {
                tree(kind < 0.74 ? lesser_tree() : valley_tree(), jx, jy, 0.5, 9.0);
            }
        }
    }
    g.dice(37);
    // The railway's trees. On the far side of the line from the camera, a belt one or two trees
    // deep: the train is seen against it. On the near side only scrub, so that it is seen at all.
    // In cuttings and on embankments the scrub is thick; in places there is nothing.
    for (const present::CentreLine& line : geo.lines) {
        double next = 2.0;
        for (const present::RailSample& sm : line.samples) {
            if (sm.dist < next) continue;
            next = sm.dist + 3.3;
            if (sm.layer != kLayerSurface) continue;
            if (sm.pos.x > 15 * 8.0 && sm.pos.x < 24.5 * 8.0 && sm.pos.y < 28.5 * 8.0) continue; // not in the station
            for (const double side : {-1.0, 1.0}) {
                g.sync(37, static_cast<int>(std::lround(sm.pos.x * 1000)) * 2 + (side > 0 ? 1 : 0), static_cast<int>(std::lround(sm.pos.y * 1000)));
                const double nx = -sm.tangent.y * side;
                const double ny = sm.tangent.x * side;
                const bool near_side = nx + ny < -0.2;
                const int kx = static_cast<int>(sm.pos.x * 7) + (side > 0 ? 5000 : 0);
                const int ky = static_cast<int>(sm.pos.y * 7);
                const double belt = fbm(sm.pos.x / 45.0 + side * 7, sm.pos.y / 45.0, 220) + 0.4 * fbm(sm.pos.x / 13.0, sm.pos.y / 13.0 + side * 5, 221);
                if (belt < (near_side ? -0.02 : -0.16)) continue;
                if (hash01(kx, ky, 94) < 0.8) {
                    const double off = 6.0 + 3.6 * hash01(kx, ky, 95);
                    scrub(sm.pos.x + nx * off, sm.pos.y + ny * off);
                }
                if (near_side) continue;
                if (hash01(kx, ky, 119) < 0.5) scrub(sm.pos.x + nx * (10.0 + 6.0 * hash01(kx, ky, 120)), sm.pos.y + ny * (10.0 + 6.0 * hash01(kx, ky, 120)));
                for (int row = 0; row < 2; ++row) {
                    if (hash01(kx + row * 31, ky, 96) > (row == 0 ? 0.6 : 0.4)) continue;
                    const double off = 9.0 + row * 6.0 + 5.0 * hash01(kx, ky + row * 17, 98);
                    const double slip = (hash01(kx + 3, ky + row, 99) - 0.5) * 3.0;
                    const double px = sm.pos.x + nx * off + sm.tangent.x * slip;
                    const double py = sm.pos.y + ny * off + sm.tangent.y * slip;
                    const bool high = natural(px / 8.0, py / 8.0) > 15.5 && hash01(kx, ky + row, 100) < 0.5;
                    tree(high ? (hash01(kx, ky, 101) < 0.6 ? "tree_pine_a" : "tree_birch_b") : (hash01(kx, ky + row, 121) < 0.62 ? lesser_tree() : valley_tree()), px, py, 0.5, 7.5);
                }
            }
        }
    }
    g.dice(38);
    // Trees along the lanes: on one side for a stretch, both for another, like the hedges.
    for (int y = 1; y < kH - 1; ++y)
        for (int x = 1; x < kW - 1; ++x) {
            if (g.ground_at(x, y) != Ground::LaneDirt || g.w.map.tile(x, y).track != 0) continue;
            const bool runs_x = Gen::is_hard(g.ground_at(x - 1, y)) || Gen::is_hard(g.ground_at(x + 1, y));
            for (const double side : {-1.0, 1.0}) {
                g.sync(38, x * 2 + (side > 0 ? 1 : 0), y);
                const double stretch = fbm(x / 5.0 + side * 3, y / 5.0, 240);
                if (stretch < 0.02 || hash01(x, y, side > 0 ? 102 : 103) > 0.6) continue;
                const char* id = g.rng.below(5) < 2 ? valley_tree() : lesser_tree();
                const double off = g.rad(id) * 0.75 + 2.7;
                const double slip = (static_cast<int>(g.rng.below(50)) - 25) / 10.0;
                tree(id, x * 8.0 + 4 + (runs_x ? slip : side * off), y * 8.0 + 4 + (runs_x ? side * off : slip), 0.55, 9.0);
            }
        }
    g.dice(39);
    // What spills out of the woods: birch and thorn first, then oak, thinning with every tile.
    for (double y = 3.0; y < kH * 8.0 - 3.0; y += 5.6) {
        g.sync(39, static_cast<int>(std::lround(y * 1000)), 0);
        for (double x = 3.0; x < kW * 8.0 - 3.0; x += 5.6) {
            const int tx = static_cast<int>(x / 8);
            const int ty = static_cast<int>(y / 8);
            if (g.ground_at(tx, ty) == Ground::ForestFloor) continue;
            int near = 9;
            for (int my = ty - 3; my <= ty + 3; ++my)
                for (int mx = tx - 3; mx <= tx + 3; ++mx)
                    if (g.w.map.has_tile(mx, my) && g.ground_at(mx, my) == Ground::ForestFloor) near = std::min(near, std::max(std::abs(mx - tx), std::abs(my - ty)));
            if (near > 2) continue;
            const int kx = static_cast<int>(x * 10);
            const int ky = static_cast<int>(y * 10);
            const double jx = x + (hash01(kx, ky, 104) - 0.5) * 5.2;
            const double jy = y + (hash01(kx, ky, 105) - 0.5) * 5.2;
            if (!open_ground(jx, jy)) continue; // the plough keeps the wood out of the crops
            const double want = (near == 1 ? 0.4 : 0.14) * (0.5 + 2.0 * std::max(0.0, fbm(jx / 19.0, jy / 19.0, 241) + 0.2));
            const double pick = hash01(kx, ky, 106);
            if (pick > want) continue;
            if (pick < want * 0.3) scrub(jx, jy);
            else tree(pick < want * 0.72 ? lesser_tree() : (natural(jx / 8.0, jy / 8.0) > 16.0 && g.rng.below(2) == 0 ? "tree_pine_a" : valley_tree()), jx, jy, 0.6, 9.0);
        }
    }
    g.dice(40);
    // Groves on the rough grass, the meadows and the pastures: trees stand in clumps with open
    // ground between, as parkland and old common do. Never in a crop.
    for (double y = 4.0; y < kH * 8.0 - 4.0; y += 5.4) {
        g.sync(40, static_cast<int>(std::lround(y * 1000)), 0);
        for (double x = 4.0; x < kW * 8.0 - 4.0; x += 5.4) {
            const int kx = static_cast<int>(x * 10);
            const int ky = static_cast<int>(y * 10);
            const double jx = x + (hash01(kx, ky, 114) - 0.5) * 5.0;
            const double jy = y + (hash01(kx, ky, 115) - 0.5) * 5.0;
            if (!open_ground(jx, jy)) continue;
            const double grove = fbm(jx / 26.0, jy / 26.0, 250) + 0.5 * fbm(jx / 9.0, jy / 9.0, 251);
            if (grove < (jy > 40 * 8.0 ? 0.3 : 0.2)) continue;
            const double pick = hash01(kx, ky, 116);
            if (pick > 0.3 + 2.0 * (grove - 0.2)) continue;
            if (pick < 0.1) scrub(jx, jy);
            else tree(pick < 0.2 ? lesser_tree() : valley_tree(), jx, jy, 0.5, 9.0);
        }
    }
    g.dice(41);
    // Thickets: thorn and bramble in patches on the rough ground, a dozen bushes together.
    for (double y = 4.0; y < kH * 8.0 - 4.0; y += 3.3) {
        g.sync(41, static_cast<int>(std::lround(y * 1000)), 0);
        for (double x = 4.0; x < kW * 8.0 - 4.0; x += 3.3) {
            const int kx = static_cast<int>(x * 10);
            const int ky = static_cast<int>(y * 10);
            const double jx = x + (hash01(kx, ky, 117) - 0.5) * 3.0;
            const double jy = y + (hash01(kx, ky, 118) - 0.5) * 3.0;
            if (!open_ground(jx, jy) || g.ground_at(static_cast<int>(jx / 8), static_cast<int>(jy / 8)) == Ground::Pasture) continue; // stock keeps a pasture clean
            if (fbm(jx / 8.0, jy / 8.0, 260) + 0.5 * fbm(jx / 31.0, jy / 31.0, 261) < 0.2 || hash01(kx, ky, 122) > 0.85) continue;
            scrub(jx, jy);
        }
    }
    g.dice(42);
    // Scrub and birch on ground too steep to mow: the terrace edge, the knoll, the cuttings, the ridge.
    for (double y = 4.0; y < kH * 8.0 - 4.0; y += 5.2) {
        g.sync(42, static_cast<int>(std::lround(y * 1000)), 0);
        for (double x = 4.0; x < kW * 8.0 - 4.0; x += 5.2) {
            const int kx = static_cast<int>(x * 10);
            const int ky = static_cast<int>(y * 10);
            const double jx = x + (hash01(kx, ky, 107) - 0.5) * 4.8;
            const double jy = y + (hash01(kx, ky, 108) - 0.5) * 4.8;
            if (!open_ground(jx, jy)) continue;
            const double steep = std::hypot(terrain.height(jx + 2.5, jy) - terrain.height(jx - 2.5, jy), terrain.height(jx, jy + 2.5) - terrain.height(jx, jy - 2.5)) / 5.0;
            const double pick = hash01(kx, ky, 109);
            if (steep < 0.16 || pick > 0.45 + 1.8 * (steep - 0.16)) continue;
            if (pick < 0.11 && !keep_open(jx, jy)) tree(g.rng.below(3) == 0 ? valley_tree() : (g.rng.below(2) != 0 ? "tree_birch_a" : "tree_birch_b"), jx, jy, 0.6, 7.0);
            else scrub(jx, jy);
        }
    }
    g.dice(43);
    // (The loop above reads the land's slope, which changed at the road bridge; the stream goes on from where it stood.)
    g.resume(0x7965dd2168f449d7ull, 0x4d2513d6d775f250ull, 0xf01c7f437701151ull, 0xe847fe7f024f8b94ull);
    g.dice(44);
    // The churchyard: dark evergreens at the gate and the corners (pines stand in for yews, which
    // have no asset), two limes, thorn along the wall. Set by hand: they overhang the roof.
    for (const auto& yw : {std::pair<double, double>{298.6, 198.0}, {326.0, 197.6}, {325.6, 163.0}, {306.5, 162.6}}) g.put("tree_pine_a", yw.first, yw.second, -1, 3.0);
    g.put("tree_lime_a", 324.8, 180.5, -1, 4.0);
    g.put("tree_lime_b", 313.5, 197.0, -1, 4.0);
    for (const auto& b : {std::pair<double, double>{297.4, 177.0}, {297.6, 186.5}, {304.0, 199.0}, {320.0, 198.8}, {327.0, 188.0}, {327.2, 170.0}, {316.0, 161.4}}) g.put(g.rng.below(2) != 0 ? "bush_a" : "bush_c", b.first, b.second, -1, 1.2);
    g.dice(45);
    // Big trees at the edges of the village and in the farmyards (those too near a roof are refused).
    for (const auto& st : {std::pair<double, double>{212.0, 172.0}, {222.0, 110.0}, {262.0, 118.0}, {270.0, 198.0}, {250.0, 236.0}, {292.0, 132.0}, {344.0, 152.0}, {208.0, 196.0}, {236.0, 78.0},
                           {254.0, 52.0}, {284.0, 218.0}, {330.0, 148.0}, {66.0, 78.0}, {44.0, 70.0}, {322.0, 372.0}, {286.0, 340.0}, {346.0, 212.0}, {198.0, 224.0}, {216.0, 60.0}})
        tree(valley_tree(), st.first, st.second, 0.7, 9.0);
    g.dice(46);
    // Telegraph poles along the main line, on the outside of the loop, every 48 m of plain track.
    for (const present::CentreLine& line : geo.lines) {
        if (line.kind != present::LineKind::Trunk || line.samples.back().dist < 60.0) continue;
        double next = 20.0;
        for (const present::RailSample& sm : line.samples) {
            if (sm.dist < next) continue;
            next = sm.dist + 48.0;
            if (sm.layer != kLayerSurface) continue;
            double nx = -sm.tangent.y; // the outside is the side away from the middle of the loop
            double ny = sm.tangent.x;
            if (nx * (sm.pos.x - 310.0) + ny * (sm.pos.y - 240.0) < 0) {
                nx = -nx;
                ny = -ny;
            }
            const double px = sm.pos.x + nx * 4.4;
            const double py = sm.pos.y + ny * 4.4;
            if (px < 2 || py < 2 || px > kW * 8 - 2 || py > kH * 8 - 2) continue;
            const Tile& tile = g.w.map.tile(static_cast<int>(px / 8), static_cast<int>(py / 8));
            if (tile.station != 0 || (tile.flags & kTileBlocked) != 0 || static_cast<Ground>(tile.ground) == Ground::Water) continue;
            if (Gen::is_hard(static_cast<Ground>(tile.ground)) || g.tdist(px, py) < 3.4 || !g.room(px, py, 0.6, 1.0)) continue;
            g.place_yaw("prop_rail_telegraph_pole", px, py, std::atan2(sm.tangent.y, sm.tangent.x) * 180.0 / 3.14159265358979 + 90.0, 0.5);
        }
    }

    g.dice(47);
    // ---- 13. Animals: in herds, where they would be ------------------------------------------
    // stay: every head stands in the same parcel as the herd's middle (inside one ring fence).
    // One sheep in six lies down (animal_sheep_c), where a flock lies up: together, in the shade
    // nearest to where they graze, never one alone at the far end of its field. A flock is run
    // twice: once as ghosts, to see where everyone would stand; then for real, and the ones
    // nearest the shade stay ghosts (their draws and their room are kept, so every other sheep
    // stands where she stood) and lie down there instead, in section 13c.
    const auto herd = [&](const char* const* ids, int kinds, double cx, double cy, double sx, double sy, int n, bool stay = false) {
        g.sync(47, static_cast<int>(std::lround(cx * 1000)), static_cast<int>(std::lround(cy * 1000)));
        const double facing = g.any_yaw(); // a herd grazes more or less one way
        const int home = g.fid[std::clamp(static_cast<int>(cx / 8), 0, kW - 1)][std::clamp(static_cast<int>(cy / 8), 0, kH - 1)];
        std::vector<std::pair<double, double>> stood;
        std::vector<char> down;
        const auto run = [&](bool trial) {
            for (int tries = 0, made = 0; tries < n * 40 && made < n; ++tries) {
                const double x = cx + (g.rng.below(2001) / 1000.0 - 1.0) * sx;
                const double y = cy + (g.rng.below(2001) / 1000.0 - 1.0) * sy;
                if (g.hard_dist(x, y, false) < 2.0 || g.hard_dist(x, y, true) < 1.0) continue;
                if (stay && g.fid[std::clamp(static_cast<int>(x / 8), 0, kW - 1)][std::clamp(static_cast<int>(y / 8), 0, kH - 1)] != home) continue;
                // (Stock graze right up to a trunk and stand under the crowns: only the trunk is in the way.)
                g.ghost = trial || (static_cast<std::size_t>(made) < down.size() && down[static_cast<std::size_t>(made)] != 0);
                const bool ok = g.strew(ids[g.rng.below(static_cast<u32>(kinds))], x, y, facing + (static_cast<int>(g.rng.below(120)) - 60), 1.5, 8.0, 0.36);
                g.ghost = false;
                if (!ok) continue;
                if (trial) stood.push_back({x, y});
                ++made;
            }
        };
        if (std::strstr(ids[0], "sheep") != nullptr) {
            const Rng keep = g.rng;
            const std::size_t ghosts = g.ghosts.size();
            run(true);
            g.lay_ghosts(ghosts);
            g.rng = keep;
            const int lie = stood.size() < 4 ? 0 : std::max(1, static_cast<int>(std::lround(static_cast<double>(stood.size()) / 6.0)));
            g.build_shade();
            double best = 1e9;
            std::pair<double, double> at{0.0, 0.0};
            std::vector<std::size_t> order(stood.size());
            for (const std::pair<double, double>& sp : g.shade) {
                if (lie == 0 || sp.first < 2.0 || sp.second < 2.0 || sp.first > kW * 8 - 2.0 || sp.second > kH * 8 - 2.0) continue;
                const int tx = static_cast<int>(sp.first / 8);
                const int ty = static_cast<int>(sp.second / 8);
                if (g.fid[tx][ty] != home || g.ground_at(tx, ty) != Ground::Pasture || g.tdist(sp.first, sp.second) < 9.0) continue;
                std::vector<double> ds;
                for (const auto& e : stood) ds.push_back(std::hypot(e.first - sp.first, e.second - sp.second));
                std::sort(ds.begin(), ds.end());
                if (ds[std::min<std::size_t>(ds.size() - 1, static_cast<std::size_t>(lie) + 2)] > 16.0) continue; // the flock is not here
                double score = 0.0;
                for (int k = 0; k < lie; ++k) score += ds[static_cast<std::size_t>(k)];
                if (score < best) {
                    best = score;
                    at = sp;
                }
            }
            if (lie > 0 && best > 1e8) std::printf("sheep: no shade near the flock of %d round (%.0f, %.0f): none lies down\n", static_cast<int>(stood.size()), cx, cy);
            if (best < 1e8) {
                for (std::size_t k = 0; k < order.size(); ++k) order[k] = k;
                std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return std::hypot(stood[a].first - at.first, stood[a].second - at.second) < std::hypot(stood[b].first - at.first, stood[b].second - at.second); });
                down.assign(stood.size(), 0);
                for (int k = 0; k < lie; ++k) down[order[static_cast<std::size_t>(k)]] = 1;
                g.lie_ups.push_back({at.first, at.second, home, lie});
            }
        }
        run(false);
    };
    const char* const kCows[] = {"animal_cow_a", "animal_cow_a_brown", "animal_cow_b", "animal_cow_b_brown", "animal_cow_c", "animal_cow_c_brown"};
    const char* const kSheep[] = {"animal_sheep_a", "animal_sheep_b"};
    const char* const kHorses[] = {"animal_horse_c"}; // the horse at grass (animal_horse_a is the one in harness)
    g.strew("prop_life_water_trough", 150.0, 212.0, 10, 0.9);
    herd(kCows, 6, 148.0, 208.0, 7.0, 5.0, 6);    // crowding the trough
    g.side_stream(6);
    herd(kCows, 6, 107.0, 198.0, 7.0, 6.0, 5, true); // under the oaks, on the pasture's side of the fence
    g.resume(0x12a0ec5010803cull, 0x988fed3532d0bcdcull, 0x62f1ba4c950a4b0full, 0xb762d6580a36ff88ull);
    herd(kCows, 6, 126.0, 226.0, 14.0, 5.0, 3);   // stragglers by the water
    herd(kCows, 6, 277.0, 362.0, 5.0, 8.0, 4);    // Home Farm's paddock
    g.side_stream(7);
    herd(kSheep, 2, 455.0, 290.0, 5.5, 14.0, 12, true); // East Hill: the open strip inside the wall, west of the wood
    herd(kSheep, 2, 452.0, 318.0, 3.5, 8.0, 5, true);
    g.resume(0xe19544c43c587c86ull, 0xac0423b358eeaf9cull, 0x53eb21236b49c32full, 0xfe25f9c13dbe54d1ull);
    herd(kSheep, 2, 374.0, 98.0, 7.0, 9.0, 9);    // the ridge
    herd(kSheep, 2, 140.0, 452.0, 22.0, 12.0, 14); // the high pasture
    // (Five cows stood in the closes by the river: in the corn and the rape, with no fence round them. Gone.)
    g.side_stream(8);
    herd(kSheep, 2, 62.0, 190.0, 10.0, 8.0, 6, true); // the hedged pasture in the west
    g.resume(0x77787b997d3d00c9ull, 0xfb289c0707857005ull, 0x5e2a5b7ea76f554eull, 0xd3be0ee9af7da282ull);
    herd(kHorses, 1, 336.0, 190.0, 4.0, 9.0, 2);  // the glebe
    g.strew("person_man_c", 452.0, 300.0, 200, 0.4); // the shepherd (strew refuses him under the trees and draws nothing; he is posted below)
    g.aside(22, [&] {
        bool shepherd = false; // unless he stands already
        for (int ny = 36; ny <= 38; ++ny)
            for (int nx = 55; nx <= 57; ++nx)
                for (const auto& at : g.placed[nx][ny]) shepherd = shepherd || (std::fabs(at.first - 452.0) < 0.01 && std::fabs(at.second - 300.0) < 0.01);
        if (!shepherd) g.post("person_man_c", 452.0, 300.0, 200);
        g.post("animal_dog_a", 453.4, 299.0, 215, 0.3); // and his dog
        // Work in the fields, posted after the trees so that no tree had to make way: two more
        // mowers in the meadow above the ford; hoeing the roots, a gang of three north of the
        // river, two south-east of the village, one at Meadow Farm's strips. Each faces along his row.
        g.post("person_mower_a", 397.5, 338.5, 90);
        g.post("person_mower_a", 395.1, 340.5, 90);
        const double hoers[][3] = {{268.0, 392.0, 90}, {270.4, 393.6, 90}, {272.6, 391.4, 90}, {443.0, 150.0, 180}, {445.2, 151.8, 180}, {132.0, 34.0, 270}};
        for (const auto& hf : hoers) {
            if (g.ground_at(static_cast<int>(hf[0] / 8), static_cast<int>(hf[1] / 8)) != Ground::FieldRoots) {
                std::fprintf(stderr, "mapgen: the hoer at %.1f, %.1f is not in a root field\n", hf[0], hf[1]);
                ++g.failures;
            }
            g.post("person_farmhand_a", hf[0], hf[1], hf[2]);
        }
        // Starlings feeding among the cattle by the trough.
        g.scatter("animal_starling_a", 141.0, 205.0, 3.0, 2.4, 6, 0.15);
        // The gangers at their huts, clearing the ditch on the cess: off the track's own tiles.
        g.post("person_labourer_a", 257.0, 424.8, 0, 0.4, 4.2);
        g.post("person_labourer_a", 424.7, 247.4, 270, 0.4, 4.2);
        // The farmyards: a dog by each farmhouse door, hens scratching about.
        g.post("animal_dog_a", 269.6, 103.0, 150, 0.3);  // Church Farm
        g.scatter("animal_hen_a", 277.4, 98.4, 2.0, 1.8, 6);
        g.post("animal_dog_a", 66.4, 62.8, 200, 0.3);    // Meadow Farm
        g.scatter("animal_hen_a", 61.5, 63.2, 2.5, 1.7, 6);
        g.post("animal_dog_a", 302.6, 350.6, 170, 0.3);  // Home Farm
        g.scatter("animal_hen_a", 308.5, 350.0, 2.5, 2.0, 5);
    });
    g.strew("person_man_b", 142.0, 214.0, 80, 0.4);  // the cowman

    // ---- 13b. Stones -------------------------------------------------------------------
    // Laid last, so that nothing made way for them, from a stream of their own.
    g.aside(24, [&] {
        g.build_fences();
        // The ford's stepping stones: the two flat-topped ones in turn, a stride apart, in a
        // line a little out of true. (rock_a is 1.3 m the long way: at 1.45 m no two touch.)
        {
            int n = 0;
            for (double y = 37.0 * 8.0 + 3.2; y < 41.0 * 8.0 - 3.0; y += 1.36 + g.rng.below(19) / 100.0, ++n)
                g.stone(0, 352.75 + (static_cast<int>(g.rng.below(45)) - 22) / 100.0, y, 0.0, false, n % 2);
        }
        // Where the river has left them: on the gravel of the inside of a bend, a boulder and a
        // low stone or two, on the dry side of the bar.
        const double bars[][3] = {{316.0, 292.6, 2}, {364.0, 272.0, 1}, {412.0, 233.0, 1}, {44.0, 324.0, 2}}; // x, y, how many low stones with the boulder
        for (const auto& b : bars) {
            const bool big = g.stone(1, b[0], b[1], 3.5);
            int low = 0;
            for (int k = 0; k < static_cast<int>(b[2]) + (big ? 0 : 1); ++k) low += g.stone(0, b[0] + (static_cast<int>(g.rng.below(50)) - 25) / 10.0, b[1] + (static_cast<int>(g.rng.below(50)) - 25) / 10.0, 3.5) ? 1 : 0;
            if (!big && low == 0) std::printf("stones: no room on the bar at (%.0f, %.0f)\n", b[0], b[1]);
        }
        // Where the rock comes through: on the steep rough ground of the ridge, the knoll and the
        // hill, a great boulder or the low outcrop, a boulder beside it and a low stone.
        const double crags[][2] = {{396.0, 84.0}, {98.0, 152.0}, {360.0, 431.0}, {34.0, 423.0}, {459.0, 323.0}, {332.0, 388.0}};
        for (const auto& c : crags) {
            if (!g.stone(2, c[0], c[1], 6.0)) {
                std::fprintf(stderr, "mapgen: no place for a great stone near %.0f, %.0f\n", c[0], c[1]);
                ++g.failures;
                continue;
            }
            const Gen::Stone at = g.stones.back();
            const double turn = g.rng.below(628) / 100.0;
            g.stone(1, at.x + 4.1 * std::cos(turn), at.y + 4.1 * std::sin(turn), 3.0);
            g.stone(0, at.x + 3.2 * std::cos(turn + 2.3), at.y + 3.2 * std::sin(turn + 2.3), 2.5);
        }
        // Where they were dragged: a boulder in the corner of a field, against its hedge, at
        // four corners far from any road and from each other.
        std::vector<std::pair<double, std::pair<double, double>>> corners;
        for (const std::pair<double, double>& node : g.field_nodes) {
            int fields = 0;
            for (const int dx : {-1, 0})
                for (const int dy : {-1, 0}) {
                    const int tx = static_cast<int>(node.first / 8) + dx;
                    const int ty = static_cast<int>(node.second / 8) + dy;
                    if (tx >= 0 && ty >= 0 && tx < kW && ty < kH && (Gen::tilled(g.ground_at(tx, ty)) || g.ground_at(tx, ty) == Ground::Pasture)) ++fields;
                }
            if (fields >= 3 && g.hard_dist(node.first, node.second, false) > 30.0 && g.tdist(node.first, node.second) > 24.0) corners.push_back({hash01(static_cast<int>(node.first), static_cast<int>(node.second), 55), node});
        }
        std::sort(corners.begin(), corners.end());
        std::vector<std::pair<double, double>> taken;
        for (const auto& c : corners) {
            if (taken.size() >= 4) break;
            bool near = false;
            for (const auto& tk : taken) near = near || std::hypot(tk.first - c.second.first, tk.second - c.second.second) < 110.0;
            if (near || !g.stone(1, c.second.first, c.second.second, 4.5, true)) continue;
            taken.push_back(c.second);
            const Gen::Stone at = g.stones.back();
            g.stone(0, at.x, at.y, 3.5, true);
        }
        std::printf("stones: %d laid; boulders in %d field corners\n", static_cast<int>(g.stones.size()), static_cast<int>(taken.size()));
    });

    // ---- 13c. One sheep in six lies down; the anglers stand by their floats ---------------
    g.aside(25, [&] {
        // The sheep that lie down (see herd(), above): beside their flock's shade, a body apart.
        int lying = 0;
        for (const Gen::LieUp& lu : g.lie_ups) {
            const double facing = g.any_yaw();
            int down = 0;
            for (double d = 0.0; d <= 4.5 && down < lu.n; d += 0.7)
                for (int k = 0; k < (d > 0.0 ? 10 : 1) && down < lu.n; ++k) {
                    const double px = lu.x + d * std::cos(k * 0.6283 + d);
                    const double py = lu.y + d * std::sin(k * 0.6283 + d);
                    if (px < 2.0 || py < 2.0 || px > kW * 8 - 2.0 || py > kH * 8 - 2.0) continue;
                    if (g.fid[static_cast<int>(px / 8)][static_cast<int>(py / 8)] != lu.parcel || g.ground_at(static_cast<int>(px / 8), static_cast<int>(py / 8)) != Ground::Pasture || !g.free_at(px, py, 0.75)) continue;
                    if (g.place_yaw("animal_sheep_c", px, py, facing + (static_cast<int>(g.rng.below(70)) - 35), 0.75)) ++down;
                }
            lying += down;
            std::printf("sheep: %d lie in the shade at (%.0f, %.0f)\n", down, lu.x, lu.y);
            if (down < lu.n) {
                std::fprintf(stderr, "mapgen: no room for %d lying sheep at %.0f, %.0f\n", lu.n - down, lu.x, lu.y);
                ++g.failures;
            }
        }
        std::printf("sheep: %d lie down\n", lying);
        present::Terrain land; // as it is now
        land.build(g.w.map);
        g.angler(land, 186.0, 262.0);  // the pond, below the embankment: the viaduct over his shoulder
        g.angler(land, 72.0, 102.0);   // the field pond
        g.angler(land, 404.0, 262.0);  // the slow reach
    });

    // ---- 14. Lines and trains ----------------------------------------------------------
    const u32 express_line = g.run(cmd::create_line(), "line").id;
    g.run(cmd::set_name(2, express_line, "Valley Circle"), "name");
    const auto track_of = [&](int column) { // the station track that runs up this column
        std::vector<PlatformRun> runs;
        g.w.station_runs(*g.w.stations.get(station), runs);
        for (std::size_t k = 0; k < runs.size(); ++k)
            if (g.w.map.tile_x(runs[k].first_tile) == column) return static_cast<i32>(k + 1);
        std::fprintf(stderr, "mapgen: no station track in column %d\n", column);
        ++g.failures;
        return 0;
    };
    g.run(cmd::line_add_stop(express_line, station, track_of(22), 25 * kTicksPerSecond), "stop");
    const u32 goods_line = g.run(cmd::create_line(), "line").id;
    g.run(cmd::set_name(2, goods_line, "Valley Goods"), "name");
    g.run(cmd::line_add_stop(goods_line, station, track_of(20), 40 * kTicksPerSecond), "stop");
    const auto make_train = [&](u32 line, std::initializer_list<const char*> consist, int tx, int ty, int off) {
        const u32 id = g.run(cmd::create_train(line), "train").id;
        for (const char* v : consist) {
            const int vt = g.content->find_vehicle(v);
            if (vt < 0) {
                std::fprintf(stderr, "mapgen: vehicle %s is not in the roster\n", v);
                std::exit(1);
            }
            g.run(cmd::train_add_vehicle(id, vt), "vehicle");
        }
        g.run(cmd::place_train(id, tx, ty, kLayerSurface, kPieceNS, 0, off), "place train");
        return id;
    };
    // The express, centred on platform 1 (96 m of platform from y = 96 m, 84.1 m of train), facing north.
    make_train(express_line, {"loco_express_a", "tender_a", "coach_a", "coach_a", "coach_a", "coach_a", "coach_brake_a"}, 22, 23, 2050);
    // The goods, waiting in the loop (80 m from y = 112 m, 51 m of train).
    make_train(goods_line, {"loco_tank_a", "wagon_coal_a", "wagon_coal_a", "wagon_coal_a", "wagon_coal_a", "wagon_coal_a", "wagon_van_a", "wagon_brake_a"}, 20, 22, 1500);

    // ---- 15. The land beyond the edge --------------------------------------------------
    // The same valley carried on: the river arriving from the west-north-west and leaving
    // east, the ridge along the north, rolling farmland to the south.
    {
        Backdrop& b = g.w.map.backdrop;
        b.cell_mm = 64000;
        b.origin_x_mm = -1536000;
        b.origin_y_mm = -1536000;
        b.w = 57;
        b.h = 57;
        b.height_dm.resize(57 * 57);
        b.cover.resize(57 * 57);
        for (int j = 0; j < 57; ++j) {
            for (int i = 0; i < 57; ++i) {
                const double cx = -192.0 + i * 8.0; // tile units
                const double cy = -192.0 + j * 8.0;
                const double outside = std::max({-cx, cx - 64.0, -cy, cy - 64.0, 0.0});
                const double near_land = natural(std::clamp(cx, -6.0, 70.0), std::clamp(cy, -6.0, 70.0));
                const double country = 9.0 + 13.0 * smooth((cy - 40.0) / 70.0) + 5.0 * smooth((10.0 - cy) / 120.0) + 9.0 * fbm(cx / 45.0, cy / 45.0, 90) + 3.0 * fbm(cx / 14.0, cy / 14.0, 91);
                double h = near_land + (country - near_land) * smooth(outside / 36.0);
                // The river's line beyond the map: it wanders, as it does inside.
                const double ry = cx < 0.0 ? 46.6 - cx * 0.10 + 5.0 * std::sin(cx / 17.0) : 24.6 + (cx - 64.0) * 0.05 + 5.0 * std::sin((cx - 64.0) / 19.0);
                const double valley = std::fabs(cy - ry);
                const bool beyond = cx < 0.0 || cx > 64.0;
                const bool river = beyond && valley < 2.4;
                if (beyond && valley < 14.0) h = std::min(h, (cx < 0.0 ? 2.8 : 1.8) + valley * 0.5);
                Ground cover = Ground::Grass;
                const double woods = fbm(cx / 22.0, cy / 22.0, 95);
                const double crops = fbm(cx / 9.0, cy / 9.0, 96);
                if (river) cover = Ground::Water;
                // Woods on the high ground and in big blocks; belts along the river; and copses
                // everywhere, small enough to be one or two samples: the valley inside the map
                // is half under trees, and the land beyond it must not look barer.
                else if (h > 18.5 || woods > 0.13 || (beyond && valley > 2.4 && valley < 8.0 && fbm(cx / 11.0, cy / 11.0, 97) > 0.0) || fbm(cx / 4.6, cy / 4.6, 98) > 0.23)
                    cover = Ground::ForestFloor;
                else if (crops > 0.12) cover = Ground::FieldCereal;
                else if (crops < -0.16) cover = Ground::FieldPloughed;
                else if (crops > 0.02) cover = Ground::Pasture;
                else if (crops < -0.08) cover = Ground::FieldRapeseed;
                b.height_dm[static_cast<std::size_t>(j) * 57 + static_cast<std::size_t>(i)] = static_cast<i16>(std::lround(std::max(h, 1.5) * 10.0));
                b.cover[static_cast<std::size_t>(j) * 57 + static_cast<std::size_t>(i)] = static_cast<u8>(cover);
            }
        }
    }

    // ---- 16. Does everything fit its site? ---------------------------------------------------
    // For the people who draw it: every bridge with what is under it, every platform end with
    // what comes next, and whether anything stands in the way of a train. For the people who
    // make it move: where the placed figures and animals would have trouble.
    {
        present::Terrain land; // as it is now, roads and all
        land.build(g.w.map);
        const Map& m = g.w.map;
        const auto wet_at = [&](double x, double y, int& level) { // is there water standing here?
            const int tx = std::clamp(static_cast<int>(x / 8), 0, kW - 1);
            const int ty = std::clamp(static_cast<int>(y / 8), 0, kH - 1);
            bool wet = false;
            for (int dy = -1; dy <= 0; ++dy)
                for (int dx = -1; dx <= 0; ++dx) {
                    // A point on a tile boundary belongs to the tiles on both sides of it.
                    const int nx = (std::fmod(x, 8.0) == 0.0 ? tx + dx : tx);
                    const int ny = (std::fmod(y, 8.0) == 0.0 ? ty + dy : ty);
                    if (!m.has_tile(nx, ny) || static_cast<Ground>(m.tile(nx, ny).ground) != Ground::Water) continue;
                    if (land.height(x, y) < m.tile(nx, ny).water_level) {
                        level = wet ? std::max(level, static_cast<int>(m.tile(nx, ny).water_level)) : m.tile(nx, ny).water_level;
                        wet = true;
                    }
                }
            return wet;
        };
        int approach_fouls = 0;
        std::printf("\nbridges (levels in metres; clearance = deck minus the water, or minus the ground where it is dry):\n");
        for (const present::StructureRun& run : geo.structures) {
            if (run.layer != kLayerBridge) continue;
            const bool ns = run.axis == kAxisNS;
            std::printf("  rail bridge, column %d, rows %d..%d (%d m), deck %d:\n", run.x, run.y, run.y + run.tiles - 1, run.tiles * 8, run.level);
            for (int i = 0; i <= run.tiles; ++i) {
                const double px = ns ? run.x * 8.0 + 4.0 : (run.x + i) * 8.0;
                const double py = ns ? (run.y + i) * 8.0 : run.y * 8.0 + 4.0;
                int level = 0;
                const bool wet = wet_at(px, py, level);
                const double ground = land.height(px, py);
                std::printf("    %-8s at (%3.0f, %3.0f): %s %4.1f, bed or ground %4.1f, clearance %4.1f\n", i == 0 || i == run.tiles ? "abutment" : "pier", px, py, wet ? "water " : "ground", wet ? level * 1.0 : ground,
                            ground, run.level - (wet ? level * 1.0 : ground));
            }
        }
        // A bridge's deck is 4.4 m clear between its parapets, and its abutments carry that width
        // back into the bank (the kit's abutment sidecar: its box, and into_bank_m). The loading
        // gauge must stay inside it all the way: a curve that is not over before the abutment
        // puts a coach's corner into the return wall. The M2 build rule asks more: straight
        // track for into_bank_m before the face, which is the kink a whole into_bank_m plus the
        // curve's tangent away. That is reported, not enforced.
        for (const present::StructureRun& run : geo.structures) {
            if (run.layer != kLayerBridge) continue;
            const bool ns = run.axis == kAxisNS;
            double lowest = 1e9; // the lowest of ground or water under the run: the clearance is taken there
            for (int i = 0; i <= run.tiles * 2; ++i) {
                const double px = ns ? run.x * 8.0 + 4.0 : run.x * 8.0 + i * 4.0;
                const double py = ns ? run.y * 8.0 + i * 4.0 : run.y * 8.0 + 4.0;
                int level = 0;
                lowest = std::min(lowest, wet_at(px, py, level) ? level * 1.0 : land.height(px, py));
            }
            const double clearance = run.level - lowest;
            double into_bank = 5.0;
            Gen::Box wall;
            const char* kit = "none";
            for (const char* a : {"bridge_girder_abutment", "bridge_arch_abutment", "bridge_viaduct_abutment"}) {
                const std::string& text = g.sidecar(a);
                double range[2] = {0.0, 1e9};
                const int got = Gen::numbers_after(text, "clearance_m", range, 2);
                if (got < 1 || clearance < range[0] || (got == 2 && clearance >= range[1])) continue;
                Gen::numbers_after(text, "into_bank_m", &into_bank, 1);
                ObjectType t;
                t.id = t.asset = a;
                wall = g.box_of(t);
                kit = a;
            }
            for (int end = 0; end < 2; ++end) {
                const double fx = ns ? run.x * 8.0 + 4.0 : (run.x + (end == 0 ? 0 : run.tiles)) * 8.0; // the face the last span meets
                const double fy = ns ? (run.y + (end == 0 ? 0 : run.tiles)) * 8.0 : run.y * 8.0 + 4.0;
                const double ix = ns ? 0.0 : (end == 0 ? -1.0 : 1.0); // into the bank
                const double iy = ns ? (end == 0 ? -1.0 : 1.0) : 0.0;
                double out = -9.0;
                double straight = 99.0;
                for (const Gen::GaugeAt& ga : g.gauge) {
                    const double along = (ga.x - fx) * ix + (ga.y - fy) * iy;
                    const double across = (ga.x - fx) * iy - (ga.y - fy) * ix;
                    if (along < -run.tiles * 4.0 || std::fabs(across) > 6.0) continue;
                    if (along > 0.0 && std::fabs(across) < 1.2 + along * 0.5 && std::fabs(ga.tx * iy - ga.ty * ix) > 0.02) straight = std::min(straight, along);
                    if (along > wall.hi[1] + 0.5) continue;
                    for (int k = 0; k < 4; ++k) { // the four corners of this metre of gauge
                        const double side = (k & 1) != 0 ? ga.right : -ga.left;
                        const double cx = ga.x + ga.ty * side + ga.tx * ((k & 2) != 0 ? 0.5 : -0.5);
                        const double cy = ga.y - ga.tx * side + ga.ty * ((k & 2) != 0 ? 0.5 : -0.5);
                        out = std::max(out, std::fabs((cx - fx) * iy - (cy - fy) * ix) - 2.2);
                    }
                }
                std::printf("    %s end (%s, clearance %.1f): the loading gauge %s the 4.4 m way through by %.2f m; straight for %.1f m before the face (the M2 rule asks for into_bank_m = %.1f)\n",
                            ns ? (end == 0 ? "south" : "north") : (end == 0 ? "west" : "east"), kit, clearance, out > 0.03 ? "LEAVES" : "clears", std::fabs(out), straight, into_bank);
                if (out > 0.03) {
                    std::fprintf(stderr, "mapgen: the bridge at column %d, row %d: the loading gauge reaches %.2f m outside the way through its %s abutment\n", run.x, run.y, out, end == 0 ? "first" : "second");
                    ++approach_fouls;
                }
            }
        }
        for (u32 i = 0; i < m.objects.slot_count(); ++i) {
            if (!m.objects.alive_at(i) || g.content->objects[m.objects.at(i).type].id != "bridge_road_stone_a") continue;
            const MapObject& o = m.objects.at(i);
            const int tx = o.x_mm / kTileMm;
            const int row = o.y_mm / kTileMm; // the corner row under the crown
            std::printf("  road bridge at (%d, %d), tiles (%d, %d..%d): the lane meets it at level %d (south) and %d (north), water %d, bed %d; the arch springs 1.9 m below the road: %.1f m above the water\n",
                        o.x_mm / 1000, o.y_mm / 1000, tx, row - 1, row, m.corner(tx, row - 1), m.corner(tx, row + 1), m.tile(tx, row).water_level, m.corner(tx, row),
                        m.corner(tx, row - 1) - 1.9 - m.tile(tx, row).water_level);
        }
        // Platform ends.
        const auto pieces_of = [&](int x, int y) {
            std::string out;
            if (!m.has_tile(x, y)) return std::string("off the map");
            const Tile& t = m.tile(x, y);
            static const char* const kNames[] = {"straight north-south", "straight east-west", "diagonal N-E", "diagonal S-E", "diagonal S-W", "diagonal N-W"};
            int n = 0;
            for (int pc = 0; pc < kPieceCount; ++pc)
                if ((t.track & (1u << pc)) != 0) {
                    out += n++ > 0 ? " + " : "";
                    out += kNames[pc];
                }
            if (n == 0) out = "no track";
            if (n > 1) out = "TURNOUT (" + out + ")";
            if (t.station != 0) out += ", station tile";
            if (t.bridge != 0) out += ", bridge";
            if (Gen::is_road(static_cast<Ground>(t.ground)) && t.track != 0) out += ", LEVEL CROSSING";
            return out;
        };
        std::printf("\nplatform ends (a station draws inside its own tiles; this is what stands beyond them):\n");
        for (u32 si = 0; si < g.w.stations.slot_count(); ++si) {
            if (!g.w.stations.alive_at(si)) continue;
            std::vector<PlatformRun> runs;
            g.w.station_runs(g.w.stations.at(si), runs);
            for (std::size_t k = 0; k < runs.size(); ++k) {
                const int x = m.tile_x(runs[k].first_tile);
                const int y0 = m.tile_y(runs[k].first_tile);
                const int y1 = y0 + runs[k].tiles - 1;
                const u8 fl = m.tile(x, y0).flags;
                std::printf("  track %zu, column %d, rows %d..%d (%d m), platform %s:\n", k + 1, x, y0, y1, runs[k].tiles * 8,
                            (fl & kTilePlatformA) != 0 ? "on the west side" : ((fl & kTilePlatformB) != 0 ? "on the east side" : "none (a siding)"));
                // How far beyond each end this track runs straight and alone: the distance to the
                // nearest rail within 1.2 m of its axis that curves or belongs to another road.
                const double axis = x * 8.0 + 4.0;
                double clear_s = 99.0;
                double clear_n = 99.0;
                for (const present::CentreLine& line : geo.lines)
                    for (const present::RailSample& sm : line.samples) {
                        if (std::fabs(sm.pos.x - axis) > 1.2 || std::fabs(sm.tangent.x) < 0.02) continue;
                        if (sm.pos.y < y0 * 8.0) clear_s = std::min(clear_s, y0 * 8.0 - sm.pos.y);
                        if (sm.pos.y > (y1 + 1) * 8.0) clear_n = std::min(clear_n, sm.pos.y - (y1 + 1) * 8.0);
                    }
                std::printf("    south end tile (%d, %d): %s | next (%d, %d): %s | then (%d, %d): %s | straight and alone for %.1f m beyond the end tile\n", x, y0, pieces_of(x, y0).c_str(), x, y0 - 1, pieces_of(x, y0 - 1).c_str(), x, y0 - 2,
                            pieces_of(x, y0 - 2).c_str(), clear_s);
                std::printf("    north end tile (%d, %d): %s | next (%d, %d): %s | then (%d, %d): %s | straight and alone for %.1f m beyond the end tile\n", x, y1, pieces_of(x, y1).c_str(), x, y1 + 1, pieces_of(x, y1 + 1).c_str(), x, y1 + 2,
                            pieces_of(x, y1 + 2).c_str(), clear_n);
                // And inside the station's own tiles: is the track straight from end to end?
                double bent = 0.0;
                for (const present::CentreLine& line : geo.lines)
                    for (const present::RailSample& sm : line.samples)
                        if (std::fabs(sm.pos.x - axis) < 1.2 && sm.pos.y > y0 * 8.0 && sm.pos.y < (y1 + 1) * 8.0 && std::fabs(sm.tangent.x) >= 0.02) bent = std::max(bent, std::min(sm.pos.y - y0 * 8.0, (y1 + 1) * 8.0 - sm.pos.y));
                if (bent > 0.0) std::printf("    a curve reaches %.1f m into this track's own end tile\n", bent);
            }
        }
        // Nothing may stand where a train runs.
        int fouls = 0;
        std::map<std::string, int> seated_far;
        struct Being {
            const char* kind; // cow, sheep, horse, duck
            double x, y;
            int herd;
        };
        std::vector<Being> beings;
        std::vector<std::pair<double, double>> benches;
        std::vector<std::pair<double, double>> carts;
        for (u32 i = 0; i < m.objects.slot_count(); ++i) {
            if (!m.objects.alive_at(i)) continue;
            const MapObject& o = m.objects.at(i);
            const std::string& id = g.content->objects[o.type].id;
            if (id == "prop_life_bench_a") benches.push_back({o.x_mm / 1000.0, o.y_mm / 1000.0});
            if (id.rfind("prop_life_cart", 0) == 0 || id.rfind("prop_life_wagon", 0) == 0 || id == "prop_life_carriage" || id == "prop_life_plough") carts.push_back({o.x_mm / 1000.0, o.y_mm / 1000.0});
        }
        std::vector<char> reach(static_cast<std::size_t>(kW) * kH, 0); // tiles a walker can get to from a road
        {
            const auto walkable = [&](int x, int y) {
                const Tile& t = m.tile(x, y);
                if (static_cast<Ground>(t.ground) == Ground::Water || (t.flags & kTileBlocked) != 0) return false;
                if (t.track != 0 && !Gen::is_road(static_cast<Ground>(t.ground)) && (t.flags & (kTilePlatformA | kTilePlatformB)) == 0) return false; // the rails, except at a crossing or on a platform
                return true;
            };
            std::vector<std::pair<int, int>> todo;
            for (int y = 0; y < kH; ++y)
                for (int x = 0; x < kW; ++x)
                    if (Gen::is_hard(g.ground_at(x, y)) && walkable(x, y)) {
                        reach[static_cast<std::size_t>(y) * kW + x] = 1;
                        todo.push_back({x, y});
                    }
            while (!todo.empty()) {
                const std::pair<int, int> at = todo.back();
                todo.pop_back();
                for (int e = 0; e < 4; ++e) {
                    const int nx = at.first + kEdgeDx[e];
                    const int ny = at.second + kEdgeDy[e];
                    if (!m.has_tile(nx, ny) || reach[static_cast<std::size_t>(ny) * kW + nx] != 0 || !walkable(nx, ny)) continue;
                    reach[static_cast<std::size_t>(ny) * kW + nx] = 1;
                    todo.push_back({nx, ny});
                }
            }
        }
        std::printf("\nlife (for whoever sets it moving):\n");
        int people = 0;
        int cut_off = 0;
        int on_platform2 = 0;
        int in_yard = 0;
        int inside = 0;
        std::map<std::string, int> small; // dogs, hens, perched birds
        int stone_count[3] = {0, 0, 0};
        int misplaced = 0;
        for (u32 i = 0; i < m.objects.slot_count(); ++i) {
            if (!m.objects.alive_at(i)) continue;
            const MapObject& o = m.objects.at(i);
            const ObjectType& type = g.content->objects[o.type];
            const std::string& id = type.id;
            const double x = o.x_mm / 1000.0;
            const double y = o.y_mm / 1000.0;
            const int tx = std::clamp(static_cast<int>(x / 8), 0, kW - 1);
            const int ty = std::clamp(static_cast<int>(y / 8), 0, kH - 1);
            {
                // Nothing may stand in the loading gauge: 1.5 m either side of every centre line and,
                // on a curve, the coach's sweep on top (Gen::build_gauge). Buildings, structures and
                // the railway's own props are tested as their sidecar's box, exactly as the engine's
                // site check tests them; everything else as a point with room round it: 0.25 m for
                // a figure or a churn, 0.7 m for a lamp, a tree, a cart. The track's own furniture
                // lies in the gauge by design; the footbridge and the goods shed are passed through.
                const bool belongs = id == "prop_rail_crossing_deck" || id == "prop_rail_buffer_stop" || id == "goods_shed_a" || id == "footbridge_a" || id.rfind("weir", 0) == 0 || id.rfind("bridge_", 0) == 0;
                const bool as_box = (type.flags & (kObjBlocks | kObjEdge)) != 0 || type.category == ObjCategory::Structure || id.rfind("prop_rail_", 0) == 0 || id.rfind("rock_", 0) == 0;
                Gen::Box box;
                if (as_box) box = g.box_of(type);
                else box.lo[0] = box.lo[1] = box.hi[0] = box.hi[1] = 0.0, box.hi[2] = 2.0;
                const double room = as_box ? 0.02 : (type.height_m >= 3 ? 0.7 : 0.25);
                const double in = belongs || m.tile(tx, ty).bridge != kAxisNone ? -9.0 : g.into_gauge(box, x, y, present::object_yaw_deg(o, type), room); // (what stands under a bridge is not in the way)
                if (in > 0.0) {
                    std::fprintf(stderr, "mapgen: %s at %.1f, %.1f stands %.2f m inside the loading gauge\n", id.c_str(), x, y, in);
                    ++fouls;
                }
            }
            if ((type.flags & (kObjBlocks | kObjEdge | kObjOnWater)) == 0 && (m.tile(tx, ty).flags & kTileBlocked) != 0 && type.category != ObjCategory::Nature && id != "goods_shed_a" && id != "footbridge_a") {
                std::printf("  INSIDE A BUILDING'S TILE: %s at (%.1f, %.1f)\n", id.c_str(), x, y);
                ++inside;
            }
            if (id.rfind("rock_", 0) == 0) {
                // A stone lies where stones lie. Big ones: rough ground or a gravel bar, or a
                // tilled field's corner against its hedge; never in water, hay or a crop, never
                // on a verge. The ford's are the two flat ones only.
                const int size = id[5] == 'a' ? 0 : (id[5] == 'b' ? 1 : 2);
                const Ground gr = g.ground_at(tx, ty);
                const bool ford = tx == 44 && ty >= 37 && ty <= 40 && std::fabs(x - 352.75) < 0.6;
                ++stone_count[size];
                const char* wrong = nullptr;
                if (gr == Ground::Water) wrong = "in the water";
                else if (ford && id != "rock_a" && id != "rock_a2") wrong = "not a stepping stone";
                else if (!ford && !Gen::rough(gr) && !(Gen::tilled(gr) && g.fence_dist(x, y) < Gen::stone_r(size) + 2.3)) wrong = "in a field, away from its edge";
                else if (!ford && size > 0 && g.hard_dist(x, y, false) < Gen::stone_r(size) + 2.5) wrong = "on a verge";
                for (u32 k = 0; k < i && wrong == nullptr; ++k) {
                    if (!m.objects.alive_at(k)) continue;
                    const MapObject& other = m.objects.at(k);
                    const std::string& oid = g.content->objects[other.type].id;
                    if (oid.rfind("rock_", 0) != 0) continue;
                    const double apart = std::hypot(other.x_mm / 1000.0 - x, other.y_mm / 1000.0 - y);
                    if (apart < Gen::stone_r(size) + Gen::stone_r(oid[5] == 'a' ? 0 : (oid[5] == 'b' ? 1 : 2))) wrong = "in another stone";
                    else if (oid == id && apart < (ford ? 1.0 : 6.0)) wrong = "beside its twin";
                }
                if (wrong != nullptr) {
                    std::fprintf(stderr, "mapgen: %s at %.1f, %.1f lies %s\n", id.c_str(), x, y, wrong);
                    ++misplaced;
                }
            }
            if (id.rfind("person_", 0) == 0) {
                ++people;
                bool reached = reach[static_cast<std::size_t>(ty) * kW + tx] != 0;
                if (!reached && g.ground_at(tx, ty) == Ground::Water && land.height(x, y) > m.tile(tx, ty).water_level + 0.15) { // on a water tile's dry margin: from the bank beside it
                    for (int e = 0; e < 4; ++e) {
                        const int nx = tx + kEdgeDx[e];
                        const int ny = ty + kEdgeDy[e];
                        reached = reached || (m.has_tile(nx, ny) && reach[static_cast<std::size_t>(ny) * kW + nx] != 0);
                    }
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) reached = reached || (m.has_tile(tx + dx, ty + dy) && reach[static_cast<std::size_t>(ty + dy) * kW + tx + dx] != 0 && std::hypot(std::clamp(x, (tx + dx) * 8.0, (tx + dx + 1) * 8.0) - x, std::clamp(y, (ty + dy) * 8.0, (ty + dy + 1) * 8.0) - y) < 6.0);
                }
                if (id == "person_angler_a") {
                    const double yaw = present::object_yaw_deg(o, type) * 3.14159265358979 / 180.0;
                    const double fx = std::sin(yaw);
                    const double fy = -std::cos(yaw);
                    const double level = m.tile(tx, ty).water_level;
                    const double above = land.height(x, y) - level;
                    const double depth = level - land.height(x + 3.0 * fx, y + 3.0 * fy);
                    double edge = 0.0;
                    while (edge < 4.0 && land.height(x + edge * fx, y + edge * fy) > level) edge += 0.05;
                    const bool good = g.ground_at(tx, ty) == Ground::Water && above > 0.2 && above < 0.4 && depth > 0.15 && edge < 2.5;
                    std::printf("  %sangler at (%.1f, %.1f): his feet %.2f m above the water, its edge %.1f m in front of him, the float over %.1f m of water\n", good ? "" : "WRONG: ", x, y, above, edge, depth);
                    if (!good) ++misplaced;
                }
                if (!reached) {
                    std::printf("  CUT OFF: %s at (%.0f, %.0f): no way there on foot from any road\n", id.c_str(), x, y);
                    ++cut_off;
                }
                if (tx == 21 && ty >= 12 && ty <= 23) ++on_platform2;
                if (m.tile(tx, ty).track != 0 && (m.tile(tx, ty).flags & (kTilePlatformA | kTilePlatformB)) == 0 && !Gen::is_road(g.ground_at(tx, ty))) {
                    std::printf("  ON THE RAILS' OWN TILE: %s at (%.1f, %.1f)\n", id.c_str(), x, y);
                    ++in_yard;
                }
                if (id.rfind("person_seated", 0) == 0) {
                    double best = 99.0;
                    for (const auto& b : benches) best = std::min(best, std::hypot(b.first - x, b.second - y));
                    if (best > 0.6) std::printf("  OFF ITS BENCH: %s at (%.1f, %.1f), %.1f m from the nearest bench\n", id.c_str(), x, y, best);
                }
            }
            if (id.rfind("animal_", 0) == 0 && (id.find("dog") != std::string::npos || id.find("hen") != std::string::npos || id.find("rook") != std::string::npos || id.find("starling") != std::string::npos)) {
                ++small[id];
                if (g.ground_at(tx, ty) == Ground::Water) std::printf("  IN THE WATER: %s at (%.1f, %.1f)\n", id.c_str(), x, y);
            } else if (id.rfind("animal_", 0) == 0) beings.push_back({id.find("cow") != std::string::npos ? "cows" : (id.find("sheep") != std::string::npos ? "sheep" : (id.find("horse") != std::string::npos ? "horses" : "ducks")), x, y, -1});
        }
        std::printf("  %d free-standing things stand inside a building's own tile\n", inside);
        std::printf("  %d people; %d cut off; %d stand on platform 2, which a walker reaches only over the footbridge at (176, 172) or across the rails;\n  %d stand on a tile that carries track and is neither a platform nor a crossing (a yard is not walked across any more)\n", people, cut_off, on_platform2, in_yard);
        for (const auto& kv : small) std::printf("  %d %s\n", kv.second, kv.first.c_str());
        std::printf("  stones: %d low, %d boulders, %d great; %d lie where a stone would not\n", stone_count[0], stone_count[1], stone_count[2], misplaced);
        // Herds: animals of one kind within 24 m of each other.
        int herds = 0;
        for (std::size_t i = 0; i < beings.size(); ++i) {
            if (beings[i].herd >= 0) continue;
            beings[i].herd = herds;
            std::vector<std::size_t> todo = {i};
            while (!todo.empty()) {
                const std::size_t at = todo.back();
                todo.pop_back();
                for (std::size_t j = 0; j < beings.size(); ++j)
                    if (beings[j].herd < 0 && beings[j].kind == beings[i].kind && std::hypot(beings[j].x - beings[at].x, beings[j].y - beings[at].y) < 24.0) {
                        beings[j].herd = herds;
                        todo.push_back(j);
                    }
            }
            ++herds;
        }
        for (int h = 0; h < herds; ++h) {
            std::map<int, int> parcels_in;
            std::map<std::string, int> grounds;
            int n = 0;
            int harnessed = 0;
            int afloat = 0;
            double cx = 0;
            double cy = 0;
            const char* kind = "";
            for (const Being& b : beings) {
                if (b.herd != h) continue;
                kind = b.kind;
                ++n;
                cx += b.x;
                cy += b.y;
                const int tx = std::clamp(static_cast<int>(b.x / 8), 0, kW - 1);
                const int ty = std::clamp(static_cast<int>(b.y / 8), 0, kH - 1);
                bool by_cart = false;
                for (const auto& c : carts) by_cart = by_cart || std::hypot(c.first - b.x, c.second - b.y) < 3.6;
                if (by_cart) {
                    ++harnessed;
                    continue;
                }
                if (g.ground_at(tx, ty) == Ground::Water) ++afloat;
                ++parcels_in[g.fid[tx][ty]];
                ++grounds[ground_name(g.ground_at(tx, ty))];
            }
            std::string where;
            bool trouble = false;
            for (const auto& kv : parcels_in) {
                const auto enc = g.enclosed.find(kv.first);
                where += (where.empty() ? "" : "; ") + std::to_string(kv.second) + (kv.first == 0 ? " on open ground (no parcel)" : " in parcel " + std::to_string(kv.first) + (enc != g.enclosed.end() ? std::string(", ringed with ") + enc->second : ", NOT RINGED"));
                if (std::strcmp(kind, "ducks") != 0 && (kv.first == 0 || enc == g.enclosed.end())) trouble = true;
            }
            if (parcels_in.size() > 1 && std::strcmp(kind, "ducks") != 0) trouble = true;
            std::string on;
            for (const auto& kv : grounds) on += (on.empty() ? "" : ", ") + std::to_string(kv.second) + " " + kv.first;
            std::printf("  %s%d %s round (%.0f, %.0f): %s%s%s%s\n", trouble ? "LOOK: " : "", n, kind, cx / n, cy / n, where.c_str(), harnessed > 0 ? (std::string(where.empty() ? "" : "; ") + std::to_string(harnessed) + " in the shafts of a cart or at a plough").c_str() : "",
                        on.empty() ? "" : (" [" + on + "]").c_str(), std::strcmp(kind, "ducks") == 0 ? (std::string("; ") + std::to_string(afloat) + " on water").c_str() : "");
        }
        // How each stocked parcel is closed: its ring by tile edges, and where the ring is open.
        {
            std::map<int, int> stocked;
            for (const Being& b : beings) {
                const int id = g.fid[std::clamp(static_cast<int>(b.x / 8), 0, kW - 1)][std::clamp(static_cast<int>(b.y / 8), 0, kH - 1)];
                bool by_cart = false;
                for (const auto& c : carts) by_cart = by_cart || std::hypot(c.first - b.x, c.second - b.y) < 3.6;
                if (id != 0 && !by_cart && std::strcmp(b.kind, "ducks") != 0) ++stocked[id];
            }
            for (const auto& kv : stocked) {
                int ring = 0;
                int laid = 0;
                int to_water = 0;
                int to_rail = 0;
                int to_road = 0;
                int other = 0;
                int at_edge = 0;
                for (int y = 0; y < kH; ++y)
                    for (int x = 0; x < kW; ++x) {
                        if (g.fid[x][y] != kv.first) continue;
                        for (int e = 0; e < 4; ++e) {
                            const int nx = x + kEdgeDx[e];
                            const int ny = y + kEdgeDy[e];
                            if (m.has_tile(nx, ny) && g.fid[nx][ny] == kv.first) continue;
                            ++ring;
                            if (g.bedge.count({x * 2 + 1 + kEdgeDx[e], y * 2 + 1 + kEdgeDy[e]}) != 0) ++laid;
                            else if (!m.has_tile(nx, ny)) ++at_edge;
                            else if (g.ground_at(nx, ny) == Ground::Water) ++to_water;
                            else if (m.tile(nx, ny).track != 0 || g.tdist((x * 2 + 1 + kEdgeDx[e]) * 4.0, (y * 2 + 1 + kEdgeDy[e]) * 4.0) < 5.5) ++to_rail;
                            else if (Gen::is_hard(g.ground_at(nx, ny))) ++to_road;
                            else ++other;
                        }
                    }
                const auto enc = g.enclosed.find(kv.first);
                std::printf("  parcel %d (%d head, %s): ring of %d tile edges, %d fenced, open: %d to water, %d to the railway (the engine's lineside fence), %d to a road or yard, %d at the map's edge, %d other\n", kv.first, kv.second,
                            enc != g.enclosed.end() ? enc->second : "no ring fence", ring, laid, to_water, to_rail, to_road, at_edge, other);
            }
            std::printf("  (about 6 in 100 fenced lengths are left out as gaps, and hedges and walls have gates: see lay_boundaries)\n");
        }
        g.failures += fouls + inside + approach_fouls + cut_off + in_yard + misplaced; // a map with something in a train's way or inside a house, or a figure nobody can walk to, is not written
    }

    if (g.failures != 0) {
        std::fprintf(stderr, "mapgen: %d problems; nothing written\n", g.failures);
        return 1;
    }

    // ---- 17. Write it, and prove the file gives back the same world ------------------------
    std::string text;
    map_save_text(g.w, text);
    World check;
    if (!map_load_text(check, g.content, text, &err)) {
        std::fprintf(stderr, "mapgen: the written map does not load: %s\n", err.c_str());
        return 1;
    }
    if (check.hash() != g.w.hash()) {
        std::fprintf(stderr, "mapgen: the written map loads to a different world\n");
        return 1;
    }
    if (!write_file(out_path.c_str(), text.data(), text.size())) {
        std::fprintf(stderr, "mapgen: cannot write %s\n", out_path.c_str());
        return 1;
    }
    int total = 0;
    std::printf("wrote %s\nobjects:\n", out_path.c_str());
    for (const auto& kv : g.counts) {
        std::printf("  %-26s %4d\n", kv.first.c_str(), kv.second);
        total += kv.second;
    }
    int pieces = 0;
    for (u32 ti = 0; ti < g.w.map.tile_count(); ++ti) {
        const Tile& t = g.w.map.tile_at(ti);
        for (int p = 0; p < kPieceCount; ++p)
            if ((t.track & (1u << p)) != 0) ++pieces;
        if (t.bridge != 0) ++pieces;
        if (t.tunnel != 0) ++pieces;
    }
    std::printf("  %-26s %4d\ntrack pieces: %d (loop: %zu), parcels: %d\n", "total", total, pieces, loop.tiles.size(), g.parcels);
    std::printf("boundaries: %d edges asked for; the laid lengths stray %.2f m from them on average, %.2f m at most\n", static_cast<int>(g.bedge.size()), g.stray_sum / std::max(1, g.stray_n), g.stray_max);

    // ---- 18. Run it: the lap, the speeds, and when the express is where ----------------------
    // (for docs/core/hollowbrook.md and the director's shot list)
    {
        struct Mark {
            int x, y;
            const char* what;
        };
        const Mark marks[] = {{22, 26, "into the S-bend"}, {25, 31, "onto the viaduct"}, {25, 40, "off the viaduct"}, {26, 47, "into the north cutting (the long diagonal)"},
                              {38, 52, "into the tunnel"}, {46, 52, "out of the tunnel"}, {55, 47, "down the east side"}, {52, 37, "along the river"}, {52, 27, "onto the river bridge"},
                              {52, 21, "over the east lane crossing"}, {48, 11, "in the ridge cutting"}, {43, 7, "onto the south side"}, {30, 4, "over the South Street crossing"},
                              {22, 8, "over the West Lane crossing"}};
        const Train& express = check.trains.at(0);
        u32 departed = 0;
        u32 arrived = 0;
        int laps = 0;
        i32 lo = 1 << 30;
        i32 hi = 0;
        u32 lap_min = 1u << 30;
        u32 lap_max = 0;
        std::size_t next_mark = 0;
        int goods_arrivals = 0;
        for (int i = 0; i < 30 * 60 * 15; ++i) {
            check.step();
            const i32 v = mm_s_from_speed_q(express.speed_q);
            const u32 tile = ref_tile(express.path[express.head_idx].ref);
            const int tx = check.map.tile_x(tile);
            const int ty = check.map.tile_y(tile);
            if (laps == 2 && next_mark < sizeof(marks) / sizeof(marks[0]) && tx == marks[next_mark].x && ty == marks[next_mark].y) {
                std::printf("  +%5.1f s  %-46s %4.0f km/h\n", (check.tick - departed) / 30.0, marks[next_mark].what, v * 3.6 / 1000.0);
                ++next_mark;
            }
            if (laps >= 1 && express.state != TrainState::Dwelling && express.state != TrainState::Starting && express.state != TrainState::Braking) {
                lo = std::min(lo, v);
                hi = std::max(hi, v);
            }
            for (const Event& e : check.events) {
                if (e.type == EventType::TrainDeparted && pool_index(e.a) == 0) {
                    departed = e.tick;
                    ++laps;
                    if (laps == 2) std::printf("the express, one lap from its departure:\n");
                }
                if (e.type == EventType::TrainArrived && pool_index(e.a) == 1) ++goods_arrivals;
                if (e.type == EventType::TrainArrived && pool_index(e.a) == 0) {
                    if (laps == 2) std::printf("  +%5.1f s  stops at platform 1\n", (e.tick - departed) / 30.0);
                    if (arrived != 0) {
                        lap_min = std::min(lap_min, e.tick - arrived);
                        lap_max = std::max(lap_max, e.tick - arrived);
                    }
                    arrived = e.tick;
                }
            }
            check.events.clear();
        }
        std::printf("in 15 minutes: %d express departures, %d goods arrivals; lap %.0f to %.0f s including the 25 s stop; running speed %.0f to %.0f km/h\n", laps, goods_arrivals,
                    lap_min / 30.0, lap_max / 30.0, lo * 3.6 / 1000.0, hi * 3.6 / 1000.0);
    }
    return 0;
}
