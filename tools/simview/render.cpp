// simview renderer. A debugging aid, not a look: flat top-down shapes with a
// little relief shading, enough to judge a map's layout and a train's motion;
// and an oblique view of simple solids from the game camera's side, for composition.
#include "render.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO_DISABLED
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "third_party/stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace simview {

using namespace wb;
using namespace wb::present;

namespace {

struct Col {
    float r, g, b;
};
constexpr Col rgb(int r, int g, int b) { return Col{static_cast<float>(r), static_cast<float>(g), static_cast<float>(b)}; }
Col mixc(Col a, Col b, double t) {
    const float f = static_cast<float>(std::clamp(t, 0.0, 1.0));
    return Col{a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f};
}
Col scalec(Col a, double s) {
    const float f = static_cast<float>(s);
    return Col{a.r * f, a.g * f, a.b * f};
}

// The sun stands in the west-south-west, 35 degrees up (docs/art/style-bible.md).
const double kSunX = -0.757;
const double kSunY = -0.313;
const double kSunZ = 0.574;
const double kShadowX = 0.924; // shadows fall to the east-north-east
const double kShadowY = 0.383;

double hash01(int x, int y, int salt) { return (hash3(static_cast<u32>(x), static_cast<u32>(y), static_cast<u32>(salt)) & 0xFFFF) / 65535.0; }

double value_noise(double x, double y, int salt) {
    const double fx = std::floor(x);
    const double fy = std::floor(y);
    const int ix = static_cast<int>(fx);
    const int iy = static_cast<int>(fy);
    const double u = x - fx;
    const double v = y - fy;
    const double a = hash01(ix, iy, salt);
    const double b = hash01(ix + 1, iy, salt);
    const double c = hash01(ix, iy + 1, salt);
    const double d = hash01(ix + 1, iy + 1, salt);
    const double su = u * u * (3 - 2 * u);
    const double sv = v * v * (3 - 2 * v);
    return (a + (b - a) * su) * (1 - sv) + (c + (d - c) * su) * sv;
}

Col ground_colour(Ground g, u8 var, double x, double y) {
    const int stage = (var >> 2) & 3;
    const int rows = var & 3;
    const double tone = 0.94 + 0.008 * ((var >> 4) & 15);
    double d = y;
    if (rows == 1) d = x;
    else if (rows == 2) d = (x - y) * 0.7071;
    else if (rows == 3) d = (x + y) * 0.7071;
    Col c = rgb(118, 160, 72);
    switch (g) {
    case Ground::Grass: c = rgb(118, 160, 72); break;
    case Ground::Meadow: {
        c = rgb(138, 172, 78);
        const double f = hash01(static_cast<int>(x * 2.2), static_cast<int>(y * 2.2), 91);
        if (f > 0.93) c = rgb(236, 226, 150);
        else if (f < 0.04) c = rgb(214, 150, 190);
        break;
    }
    case Ground::Pasture: c = rgb(128, 168, 86); break;
    case Ground::FieldCereal: {
        c = stage == 2 ? rgb(218, 190, 100) : (stage == 3 ? rgb(204, 184, 126) : (stage == 1 ? rgb(152, 186, 90) : rgb(180, 190, 98)));
        c = scalec(c, tone * (1.0 + 0.045 * std::sin(d * 6.2832 / 2.4)));
        break;
    }
    case Ground::FieldRapeseed: c = scalec(rgb(234, 208, 62), tone * (1.0 + 0.04 * std::sin(d * 6.2832 / 2.8))); break;
    case Ground::FieldRoots: c = scalec(mixc(rgb(92, 142, 72), rgb(146, 112, 84), std::sin(d * 6.2832 / 1.8) > 0.2 ? 1.0 : 0.0), tone); break;
    case Ground::FieldPloughed: c = scalec(rgb(134, 98, 72), tone * (1.0 + 0.09 * std::sin(d * 6.2832 / 1.3))); break;
    case Ground::ForestFloor: c = rgb(88, 116, 62); break;
    case Ground::Rock: c = rgb(150, 146, 138); break;
    case Ground::Sand: c = rgb(206, 190, 150); break;
    case Ground::Water: c = rgb(96, 110, 84); break; // the bed
    case Ground::RoadCobble: c = rgb(170, 162, 150); break;
    case Ground::LaneDirt: c = rgb(180, 154, 116); break;
    case Ground::Paving: c = rgb(194, 186, 170); break;
    case Ground::Gravel: c = rgb(174, 168, 154); break;
    case Ground::Garden: {
        c = rgb(120, 164, 88);
        const double f = hash01(static_cast<int>(x * 1.4), static_cast<int>(y * 1.4), 17);
        if (f > 0.86) c = rgb(226, 120, 130);
        else if (f < 0.1) c = rgb(240, 230, 160);
        break;
    }
    default: break;
    }
    return c;
}

bool is_road_like(Ground g) { return g == Ground::RoadCobble || g == Ground::LaneDirt || g == Ground::Paving || g == Ground::Gravel; }

bool has(const std::string& id, const char* part) { return id.find(part) != std::string::npos; }

} // namespace

struct Renderer::Canvas {
    int w = 0;
    int h = 0;
    unsigned char* px = nullptr;
    double x0 = 0;
    double y1 = 0;
    double scale = 1; // canvas pixels per metre

    void blend(int ix, int iy, Col c, double a) const {
        unsigned char* p = px + (static_cast<std::size_t>(iy) * static_cast<std::size_t>(w) + static_cast<std::size_t>(ix)) * 3;
        const float f = static_cast<float>(a);
        p[0] = static_cast<unsigned char>(std::clamp(p[0] + (c.r - p[0]) * f, 0.0f, 255.0f));
        p[1] = static_cast<unsigned char>(std::clamp(p[1] + (c.g - p[1]) * f, 0.0f, 255.0f));
        p[2] = static_cast<unsigned char>(std::clamp(p[2] + (c.b - p[2]) * f, 0.0f, 255.0f));
    }
    template <class Inside>
    void fill(double bx0, double by0, double bx1, double by1, Col c, double a, Inside inside) const {
        const int ix0 = std::max(0, static_cast<int>(std::floor((bx0 - x0) * scale)));
        const int ix1 = std::min(w - 1, static_cast<int>(std::ceil((bx1 - x0) * scale)));
        const int iy0 = std::max(0, static_cast<int>(std::floor((y1 - by1) * scale)));
        const int iy1 = std::min(h - 1, static_cast<int>(std::ceil((y1 - by0) * scale)));
        for (int iy = iy0; iy <= iy1; ++iy) {
            const double wy = y1 - (iy + 0.5) / scale;
            for (int ix = ix0; ix <= ix1; ++ix) {
                const double wx = x0 + (ix + 0.5) / scale;
                if (inside(wx, wy)) blend(ix, iy, c, a);
            }
        }
    }
    void disc(double cx, double cy, double r, Col c, double a) const {
        fill(cx - r, cy - r, cx + r, cy + r, c, a, [&](double x, double y) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r; });
    }
    void capsule(double ax, double ay, double bx, double by, double hw, Col c, double a) const {
        const double dx = bx - ax;
        const double dy = by - ay;
        const double len2 = dx * dx + dy * dy;
        fill(std::min(ax, bx) - hw, std::min(ay, by) - hw, std::max(ax, bx) + hw, std::max(ay, by) + hw, c, a, [&](double x, double y) {
            double t = len2 > 1e-12 ? ((x - ax) * dx + (y - ay) * dy) / len2 : 0.0;
            t = std::clamp(t, 0.0, 1.0);
            const double ex = ax + dx * t - x;
            const double ey = ay + dy * t - y;
            return ex * ex + ey * ey <= hw * hw;
        });
    }
    // Oriented box: centre, unit forward, half length along forward, half width across.
    void box(double cx, double cy, double fx, double fy, double hl, double hw, Col c, double a) const {
        const double ext = std::fabs(fx) * hl + std::fabs(fy) * hw;
        const double eyt = std::fabs(fy) * hl + std::fabs(fx) * hw;
        fill(cx - ext, cy - eyt, cx + ext, cy + eyt, c, a, [&](double x, double y) {
            const double lx = (x - cx) * fx + (y - cy) * fy;
            const double ly = -(x - cx) * fy + (y - cy) * fx;
            return std::fabs(lx) <= hl && std::fabs(ly) <= hw;
        });
    }
    void rect(double rx0, double ry0, double rx1, double ry1, Col c, double a) const {
        fill(rx0, ry0, rx1, ry1, c, a, [&](double x, double y) { return x >= rx0 && x <= rx1 && y >= ry0 && y <= ry1; });
    }
    // The shadow of an axis-aligned box of the given height: the box swept towards the east-north-east.
    void box_shadow(double rx0, double ry0, double rx1, double ry1, double height) const {
        const double len = std::min(height * 0.55, 12.0);
        const double sx = kShadowX * len;
        const double sy = kShadowY * len;
        fill(rx0, ry0, rx1 + sx, ry1 + sy, rgb(20, 24, 40), 0.24, [&](double x, double y) {
            // Inside the sweep when some point of the box lies back along the shadow direction.
            const double t0 = std::max({0.0, (x - rx1) / sx, (y - ry1) / sy});
            const double t1 = std::min({1.0, (x - rx0) / sx, (y - ry0) / sy});
            return t0 <= t1;
        });
    }
};

void Renderer::set_scene(const Snapshot& snap, const ViewOptions& view_in) {
    const Map& map = snap.map->map;
    const Content& content = *snap.map->content;
    view_ = view_in;
    if (view_.x1 <= view_.x0 || view_.y1 <= view_.y0) {
        view_.x0 = -view_.margin_m;
        view_.y0 = -view_.margin_m;
        view_.x1 = map.width() * kTileM + view_.margin_m;
        view_.y1 = map.height() * kTileM + view_.margin_m;
    }
    out_w_ = std::max(1, static_cast<int>(std::lround((view_.x1 - view_.x0) * view_.ppm)));
    out_h_ = std::max(1, static_cast<int>(std::lround((view_.y1 - view_.y0) * view_.ppm)));
    cw_ = out_w_ * view_.ss;
    ch_ = out_h_ * view_.ss;
    bg_.assign(static_cast<std::size_t>(cw_) * static_cast<std::size_t>(ch_) * 3, 0);
    Canvas cv;
    cv.w = cw_;
    cv.h = ch_;
    cv.px = bg_.data();
    cv.x0 = view_.x0;
    cv.y1 = view_.y1;
    cv.scale = view_.ppm * view_.ss;

    Terrain terrain;
    terrain.build(map);
    TrackGeometry geo;
    GeometryOptions gopt;
    gopt.straight_step_m = 1.0;
    gopt.curve_step_m = 0.4;
    build_track_geometry(map, &terrain, gopt, geo);
    const double map_w = map.width() * kTileM;
    const double map_h = map.height() * kTileM;
    const double px_m = 1.0 / cv.scale;

    // ---- Land and water ------------------------------------------------------
    for (int iy = 0; iy < ch_; ++iy) {
        const double wy = cv.y1 - (iy + 0.5) * px_m;
        for (int ix = 0; ix < cw_; ++ix) {
            const double wx = cv.x0 + (ix + 0.5) * px_m;
            const double z = terrain.height(wx, wy);
            const double zx = terrain.height(wx + 0.3, wy);
            const double zy = terrain.height(wx, wy + 0.3);
            const Vec3 n = unit3(Vec3{-(zx - z) / 0.3, -(zy - z) / 0.3, 1.0});
            const double ndotl = n.x * kSunX + n.y * kSunY + n.z * kSunZ;
            double shade = std::clamp(0.20 + 1.39 * ndotl, 0.45, 1.5);
            Col c{};
            const bool inside = wx >= 0 && wy >= 0 && wx < map_w && wy < map_h;
            bool water = false;
            if (inside) {
                const int tx = static_cast<int>(wx / kTileM);
                const int ty = static_cast<int>(wy / kTileM);
                const Tile& t = map.tile(tx, ty);
                Ground g = static_cast<Ground>(t.ground);
                if (g == Ground::RoadCobble || g == Ground::LaneDirt) {
                    // A ribbon through the tile towards each neighbouring road, yard or square.
                    const double half = g == Ground::RoadCobble ? 2.7 : 1.8;
                    const double lx = wx - (tx + 0.5) * kTileM;
                    const double ly = wy - (ty + 0.5) * kTileM;
                    double best = std::hypot(lx, ly);
                    for (int e = 0; e < 4; ++e) {
                        const int nx = tx + kEdgeDx[e];
                        const int ny = ty + kEdgeDy[e];
                        if (map.has_tile(nx, ny) && !is_road_like(static_cast<Ground>(map.tile(nx, ny).ground))) continue;
                        const double along = lx * kEdgeDx[e] + ly * kEdgeDy[e];
                        const double across = -lx * kEdgeDy[e] + ly * kEdgeDx[e];
                        best = std::min(best, along >= 0 ? std::fabs(across) : std::hypot(along, across));
                    }
                    if (best > half) g = Ground::Grass;
                }
                c = ground_colour(g, t.ground_var, wx, wy);
                c = scalec(c, 0.95 + 0.07 * hash01(tx, ty, 5) * (g == Ground::Grass || g == Ground::Meadow || g == Ground::Pasture ? 1.0 : 0.3));
                if (t.forest_type != 0) c = mixc(c, rgb(60, 104, 60), t.forest_density / 320.0);
                if (static_cast<Ground>(t.ground) == Ground::Water && z < t.water_level - 0.02) {
                    const double depth = t.water_level - z;
                    c = mixc(rgb(96, 158, 148), rgb(34, 96, 104), depth / 1.8);
                    if (depth < 0.10) c = mixc(c, rgb(214, 226, 214), 0.6);
                    c = scalec(c, 0.97 + 0.06 * value_noise(wx / 3.0, wy / 3.0, 3));
                    shade = 1.0;
                    water = true;
                }
            } else {
                // Beyond the edge: the backdrop's cover, a little paler.
                const Backdrop& b = map.backdrop;
                Ground g = Ground::Grass;
                if (b.cell_mm > 0 && b.w > 0) {
                    const int bx = std::clamp(static_cast<int>(std::lround((wx * 1000.0 - b.origin_x_mm) / b.cell_mm)), 0, b.w - 1);
                    const int by = std::clamp(static_cast<int>(std::lround((wy * 1000.0 - b.origin_y_mm) / b.cell_mm)), 0, b.h - 1);
                    g = static_cast<Ground>(b.cover[static_cast<std::size_t>(by) * static_cast<std::size_t>(b.w) + static_cast<std::size_t>(bx)]);
                }
                c = mixc(ground_colour(g, 0, wx, wy), rgb(170, 180, 150), 0.35);
                if (g == Ground::Water) c = rgb(70, 124, 124);
            }
            if (!water) {
                c = scalec(c, shade * (0.90 + 0.009 * z) * (0.96 + 0.08 * value_noise(wx / 1.7, wy / 1.7, 1)));
                if (view_.contours) {
                    const double grad = std::hypot(zx - z, zy - z) / 0.3;
                    const double off = std::fabs(z / 2.0 - std::round(z / 2.0)) * 2.0;
                    if (grad > 0.02 && off < grad * px_m * 0.9) c = scalec(c, 0.86);
                }
            }
            cv.blend(ix, iy, c, 1.0);
        }
    }
    if (view_.grid) {
        for (int x = 0; x <= map.width(); ++x) cv.capsule(x * kTileM, 0, x * kTileM, map_h, 0.5 * px_m, rgb(0, 0, 0), 0.18);
        for (int y = 0; y <= map.height(); ++y) cv.capsule(0, y * kTileM, map_w, y * kTileM, 0.5 * px_m, rgb(0, 0, 0), 0.18);
    }

    // ---- What the objects are ---------------------------------------------------
    struct Obj {
        const MapObject* o;
        const ObjectType* t;
        double x, y, r;
    };
    std::vector<Obj> objs;
    for (u32 i = 0; i < map.objects.slot_count(); ++i) {
        if (!map.objects.alive_at(i)) continue;
        const MapObject& o = map.objects.at(i);
        const ObjectType& t = content.objects[o.type];
        double r = t.radius_dm / 10.0;
        if (r == 0.0 && t.category == ObjCategory::Nature) r = has(t.id, "bush") ? 1.3 : (has(t.id, "reeds") ? 0.9 : 4.0);
        if (has(t.id, "rock_")) r = has(t.id, "rock_a") ? 0.6 : (has(t.id, "rock_b") ? 1.2 : 1.85); // the three sizes of stone (the registry gives one radius)
        objs.push_back({&o, &t, o.x_mm / 1000.0, o.y_mm / 1000.0, r});
    }
    const auto footprint = [](const Obj& ob, double& hx, double& hy) {
        const bool turned = (ob.o->rot & 1) != 0;
        hx = (turned ? ob.t->fp_h : ob.t->fp_w) * kTileM / 2.0;
        hy = (turned ? ob.t->fp_w : ob.t->fp_h) * kTileM / 2.0;
    };

    // ---- Shadows --------------------------------------------------------------
    for (const Obj& ob : objs) {
        const ObjectType& t = *ob.t;
        if ((t.flags & kObjBlocks) != 0 && (t.flags & kObjOnWater) == 0) {
            double hx = 0;
            double hy = 0;
            footprint(ob, hx, hy);
            const double inset = has(t.id, "windmill") ? 3.6 : 0.9;
            cv.box_shadow(ob.x - hx + inset, ob.y - hy + inset, ob.x + hx - inset, ob.y + hy - inset, t.height_m);
        } else if (t.category == ObjCategory::Nature && (t.flags & (kObjEdge | kObjOnWater)) == 0 && ob.r > 1.0) {
            const double reach = ob.r * 0.6 + t.height_m * 0.22;
            cv.disc(ob.x + kShadowX * reach, ob.y + kShadowY * reach, ob.r * 0.95, rgb(20, 30, 40), 0.24);
        } else if (has(t.id, "haystack") || has(t.id, "water_tower") || has(t.id, "signal_box")) {
            cv.disc(ob.x + kShadowX * 2.0, ob.y + kShadowY * 2.0, 2.2, rgb(20, 30, 40), 0.25);
        }
    }

    // ---- Structures on the water ------------------------------------------------
    for (const Obj& ob : objs) {
        const ObjectType& t = *ob.t;
        if (has(t.id, "bridge_road")) {
            double hx = 0;
            double hy = 0;
            footprint(ob, hx, hy);
            const bool along_y = hy > hx;
            cv.rect(ob.x - (along_y ? 3.2 : hx), ob.y - (along_y ? hy : 3.2), ob.x + (along_y ? 3.2 : hx), ob.y + (along_y ? hy : 3.2), rgb(150, 142, 126), 1.0);
            cv.rect(ob.x - (along_y ? 2.6 : hx), ob.y - (along_y ? hy : 2.6), ob.x + (along_y ? 2.6 : hx), ob.y + (along_y ? hy : 2.6), rgb(176, 168, 154), 1.0);
        } else if (has(t.id, "weir")) {
            // The crest runs along the asset's X, turned by the rotation; the water falls towards its -Y.
            const double turn = ((ob.o->rot & 3) * 90.0 + ob.o->fine * (90.0 / 64.0)) * kPiD / 180.0;
            const double cx = 4.0 * std::cos(turn);
            const double cy = 4.0 * std::sin(turn);
            const double fx = std::sin(turn); // downstream
            const double fy = -std::cos(turn);
            cv.capsule(ob.x - cx + fx * 1.6, ob.y - cy + fy * 1.6, ob.x + cx + fx * 1.6, ob.y + cy + fy * 1.6, 1.3, rgb(226, 236, 232), 0.9); // white water below it
            cv.capsule(ob.x - cx, ob.y - cy, ob.x + cx, ob.y + cy, has(t.id, "end") ? 0.9 : 0.45, rgb(140, 134, 122), 1.0);
        }
    }

    // ---- Track ----------------------------------------------------------------
    const auto covered = [&](const RailSample& s) { return s.layer == kLayerTunnel && terrain.height(s.pos.x, s.pos.y) - s.pos.z > 2.0; };
    for (const CentreLine& line : geo.lines) { // bridge decks first: they lie under the ballast
        for (std::size_t i = 1; i < line.samples.size(); ++i) {
            const RailSample& a = line.samples[i - 1];
            const RailSample& b = line.samples[i];
            if (a.layer != kLayerBridge || b.layer != kLayerBridge) continue;
            cv.capsule(a.pos.x + kShadowX * 5, a.pos.y + kShadowY * 5, b.pos.x + kShadowX * 5, b.pos.y + kShadowY * 5, 3.0, rgb(20, 30, 44), 0.22);
        }
    }
    for (const CentreLine& line : geo.lines) {
        for (std::size_t i = 1; i < line.samples.size(); ++i) {
            const RailSample& a = line.samples[i - 1];
            const RailSample& b = line.samples[i];
            if (a.layer != kLayerBridge || b.layer != kLayerBridge) continue;
            cv.capsule(a.pos.x, a.pos.y, b.pos.x, b.pos.y, 3.5, rgb(140, 132, 116), 1.0);
            cv.capsule(a.pos.x, a.pos.y, b.pos.x, b.pos.y, 3.0, rgb(188, 178, 158), 1.0);
        }
    }
    for (const CentreLine& line : geo.lines) {
        for (std::size_t i = 1; i < line.samples.size(); ++i) {
            const RailSample& a = line.samples[i - 1];
            const RailSample& b = line.samples[i];
            if (covered(a) && covered(b)) continue;
            cv.capsule(a.pos.x, a.pos.y, b.pos.x, b.pos.y, a.layer == kLayerBridge ? 2.2 : 2.55, rgb(150, 141, 128), 1.0);
        }
    }
    const bool fine = cv.scale >= 3.9;
    for (const CentreLine& line : geo.lines) {
        double next_sleeper = 0.4;
        for (std::size_t i = 1; i < line.samples.size(); ++i) {
            const RailSample& a = line.samples[i - 1];
            const RailSample& b = line.samples[i];
            const double ax = a.pos.x;
            const double ay = a.pos.y;
            const double bx = b.pos.x;
            const double by = b.pos.y;
            const double len = std::hypot(bx - ax, by - ay);
            if (len < 1e-9) continue;
            const double ux = (bx - ax) / len;
            const double uy = (by - ay) / len;
            if (covered(a) && covered(b)) {
                // In a tunnel: a faint dashed line so the route can still be read.
                if (static_cast<int>(a.dist / 3.0) % 2 == 0) cv.capsule(ax, ay, bx, by, 0.5, rgb(40, 40, 50), 0.35);
                continue;
            }
            if (fine) {
                while (next_sleeper <= b.dist) {
                    const double k = (next_sleeper - a.dist) / std::max(1e-9, b.dist - a.dist);
                    const double sx = ax + (bx - ax) * k;
                    const double sy = ay + (by - ay) * k;
                    cv.capsule(sx - uy * 1.25, sy + ux * 1.25, sx + uy * 1.25, sy - ux * 1.25, 0.13, rgb(98, 76, 58), 1.0);
                    next_sleeper += 0.8;
                }
            }
            for (const double side : {-0.7175, 0.7175}) {
                cv.capsule(ax - uy * side, ay + ux * side, bx - uy * side, by + ux * side, fine ? 0.09 : 0.16, rgb(64, 66, 74), fine ? 1.0 : 0.85);
            }
        }
    }

    // ---- Platforms --------------------------------------------------------------
    for (int ty = 0; ty < map.height(); ++ty) {
        for (int tx = 0; tx < map.width(); ++tx) {
            const Tile& t = map.tile(tx, ty);
            if (t.station == 0 || (t.flags & (kTilePlatformA | kTilePlatformB)) == 0) continue;
            const bool ew = t.track == piece_bit(kPieceEW);
            const double cx = (tx + 0.5) * kTileM;
            const double cy = (ty + 0.5) * kTileM;
            for (int side = 0; side < 2; ++side) {
                if ((t.flags & (side == 0 ? kTilePlatformA : kTilePlatformB)) == 0) continue;
                const double sgn = side == 0 ? -1.0 : 1.0;
                const double lo = sgn > 0 ? 1.55 : -4.0;
                const double hi = sgn > 0 ? 4.0 : -1.55;
                if (ew) {
                    cv.rect(tx * kTileM, cy + lo, (tx + 1) * kTileM, cy + hi, rgb(196, 186, 168), 1.0);
                    cv.rect(tx * kTileM, cy + (sgn > 0 ? 1.55 : -1.85), (tx + 1) * kTileM, cy + (sgn > 0 ? 1.85 : -1.55), rgb(236, 232, 220), 1.0);
                } else {
                    cv.rect(cx + lo, ty * kTileM, cx + hi, (ty + 1) * kTileM, rgb(196, 186, 168), 1.0);
                    cv.rect(cx + (sgn > 0 ? 1.55 : -1.85), ty * kTileM, cx + (sgn > 0 ? 1.85 : -1.55), (ty + 1) * kTileM, rgb(236, 232, 220), 1.0);
                }
            }
        }
    }

    // ---- Hedges, fences, walls ---------------------------------------------------
    for (const Obj& ob : objs) {
        const ObjectType& t = *ob.t;
        if ((t.flags & kObjEdge) == 0) continue;
        // An 8 m length: it runs east-west at rotation 0 and is turned from there.
        const double run = ((ob.o->rot & 3) * 90.0 + ob.o->fine * (90.0 / 64.0)) * kPiD / 180.0;
        const double hx = 4.0 * std::cos(run);
        const double hy = 4.0 * std::sin(run);
        if (has(t.id, "hedge")) {
            cv.capsule(ob.x - hx + kShadowX * 0.8, ob.y - hy + kShadowY * 0.8, ob.x + hx + kShadowX * 0.8, ob.y + hy + kShadowY * 0.8, 0.8, rgb(20, 30, 40), 0.22);
            cv.capsule(ob.x - hx, ob.y - hy, ob.x + hx, ob.y + hy, 0.85, rgb(58, 104, 52), 1.0);
            cv.capsule(ob.x - hx - 0.2, ob.y - hy - 0.1, ob.x + hx - 0.2, ob.y + hy - 0.1, 0.4, rgb(84, 134, 66), 1.0);
        } else if (has(t.id, "wall")) {
            cv.capsule(ob.x - hx, ob.y - hy, ob.x + hx, ob.y + hy, 0.35, rgb(170, 164, 150), 1.0);
        } else {
            cv.capsule(ob.x - hx, ob.y - hy, ob.x + hx, ob.y + hy, 0.16, rgb(232, 228, 214), 1.0);
        }
    }

    // ---- Small things -----------------------------------------------------------
    for (const Obj& ob : objs) {
        const ObjectType& t = *ob.t;
        if ((t.flags & (kObjBlocks | kObjEdge)) != 0 || (t.category == ObjCategory::Nature && !has(t.id, "haystack"))) continue;
        // The long axis of a small thing: across its front (free-standing things turn freely).
        const double turn = ((ob.o->rot & 3) * 90.0 + ob.o->fine * (90.0 / 64.0)) * kPiD / 180.0;
        const double fx = std::fabs(std::cos(turn)) < 1e-9 ? 0.0 : std::cos(turn);
        const double fy = std::fabs(std::sin(turn)) < 1e-9 ? 0.0 : std::sin(turn);
        if (has(t.id, "haystack")) {
            cv.disc(ob.x, ob.y, 2.1, rgb(204, 172, 92), 1.0);
            cv.disc(ob.x - 0.5, ob.y - 0.3, 1.2, rgb(228, 200, 118), 1.0);
        } else if (has(t.id, "cow")) {
            cv.box(ob.x, ob.y, fx, fy, 1.2, 0.42, has(t.id, "brown") ? rgb(120, 78, 50) : rgb(238, 236, 228), 1.0);
            cv.disc(ob.x + fx * 0.5, ob.y + fy * 0.5, 0.3, rgb(40, 36, 34), 1.0);
        } else if (has(t.id, "horse")) {
            cv.box(ob.x, ob.y, fx, fy, 1.3, 0.4, has(t.id, "horse_c") ? rgb(160, 158, 150) : rgb(96, 62, 42), 1.0); // the grey at grass, the bay in harness
        } else if (has(t.id, "dog")) {
            cv.box(ob.x, ob.y, fx, fy, 0.5, 0.2, rgb(38, 38, 42), 1.0);
            cv.disc(ob.x, ob.y, 0.16, rgb(232, 230, 224), 1.0);
        } else if (has(t.id, "hen")) {
            cv.disc(ob.x, ob.y, 0.22, rgb(150, 98, 60), 1.0);
        } else if (has(t.id, "rook") || has(t.id, "starling")) {
            cv.disc(ob.x, ob.y, has(t.id, "rook") ? 0.22 : 0.14, rgb(22, 22, 26), 1.0);
        } else if (has(t.id, "sheep")) {
            cv.disc(ob.x, ob.y, 0.6, rgb(240, 238, 226), 1.0);
        } else if (has(t.id, "duck")) {
            cv.disc(ob.x, ob.y, 0.35, rgb(246, 246, 240), 1.0);
        } else if (has(t.id, "boat") || has(t.id, "punt")) {
            cv.box(ob.x, ob.y, fx, fy, 2.2, 0.75, rgb(130, 88, 56), 1.0);
            cv.box(ob.x, ob.y, fx, fy, 1.5, 0.45, rgb(196, 168, 124), 1.0);
        } else if (has(t.id, "jetty")) {
            cv.box(ob.x, ob.y, fy, fx, 2.1, 0.8, rgb(150, 122, 90), 1.0);
        } else if (has(t.id, "goods_shed")) {
            // Long axis along y at rotation 0; the track runs through it.
            cv.box(ob.x + kShadowX * 3, ob.y + kShadowY * 3, fy, fx, 7.5, 3.4, rgb(20, 30, 40), 0.24);
            cv.box(ob.x, ob.y, fy, fx, 7.5, 3.4, rgb(150, 86, 60), 1.0);
            cv.box(ob.x, ob.y, fy, fx, 7.5, 0.15, rgb(96, 56, 40), 1.0);
        } else if (has(t.id, "crossing_deck")) {
            cv.box(ob.x, ob.y, fx, fy, 4.0, 3.0, rgb(140, 112, 84), 0.9);
        } else if (has(t.id, "crossing_gate")) {
            const double gx = ob.o->rot == 0 ? 1.0 : (ob.o->rot == 2 ? -1.0 : 0.0);
            const double gy = ob.o->rot == 1 ? 1.0 : (ob.o->rot == 3 ? -1.0 : 0.0);
            cv.capsule(ob.x, ob.y, ob.x + gx * 3.0, ob.y + gy * 3.0, 0.14, rgb(246, 244, 236), 1.0);
            cv.disc(ob.x + gx * 2.2, ob.y + gy * 2.2, 0.3, rgb(206, 44, 40), 1.0);
        } else if (has(t.id, "telegraph")) {
            cv.disc(ob.x, ob.y, 0.28, rgb(70, 52, 40), 1.0);
        } else if (has(t.id, "water_tower")) {
            cv.disc(ob.x, ob.y, 2.1, rgb(126, 74, 54), 1.0);
            cv.disc(ob.x - 0.4, ob.y - 0.2, 1.3, rgb(164, 100, 72), 1.0);
        } else if (has(t.id, "signal_box")) {
            cv.box(ob.x, ob.y, fx, fy, 2.8, 1.7, rgb(92, 104, 122), 1.0);
            cv.box(ob.x, ob.y, fx, fy, 2.8, 0.2, rgb(128, 140, 156), 1.0);
        } else if (has(t.id, "coal")) {
            cv.box(ob.x, ob.y, fx, fy, 3.0, 1.4, rgb(44, 42, 44), 1.0);
        } else if (has(t.id, "footbridge")) {
            // Spans across the tracks: along x at rotation 0.
            cv.box(ob.x + kShadowX * 3, ob.y + kShadowY * 3, fx, fy, 8.0, 1.3, rgb(20, 30, 40), 0.22);
            cv.box(ob.x, ob.y, fx, fy, 8.0, 1.3, rgb(214, 208, 190), 1.0);
            cv.box(ob.x, ob.y, fx, fy, 8.0, 0.8, rgb(150, 136, 112), 1.0);
            for (const double end : {-6.8, 6.8}) cv.box(ob.x + fx * end - fy * 2.2, ob.y + fy * end - fx * 2.2, -fy, -fx, 2.4, 0.9, rgb(196, 188, 168), 1.0);
        } else if (has(t.id, "signal")) {
            cv.disc(ob.x, ob.y, 0.45, rgb(236, 236, 230), 1.0);
            cv.box(ob.x + fx * 0.7, ob.y + fy * 0.7, fx, fy, 0.7, 0.2, rgb(206, 44, 40), 1.0);
        } else if (has(t.id, "lamp")) {
            cv.disc(ob.x, ob.y, 0.32, rgb(250, 236, 170), 1.0);
        } else if (has(t.id, "crane")) {
            cv.disc(ob.x, ob.y, 0.5, rgb(52, 70, 60), 1.0);
            cv.box(ob.x + fx * 0.9, ob.y + fy * 0.9, fx, fy, 0.9, 0.14, rgb(52, 70, 60), 1.0);
        } else if (has(t.id, "well")) {
            cv.disc(ob.x, ob.y, 1.3, rgb(150, 144, 132), 1.0);
            cv.disc(ob.x, ob.y, 0.8, rgb(60, 110, 120), 1.0);
        } else if (has(t.id, "stall")) {
            cv.box(ob.x, ob.y, fx, fy, 1.8, 1.2, (ob.o->variant & 1) != 0 ? rgb(196, 70, 60) : rgb(232, 222, 190), 1.0);
            cv.box(ob.x, ob.y, fx, fy, 1.8, 0.4, rgb(240, 236, 226), 1.0);
        } else if (has(t.id, "cart") || has(t.id, "wagon_delivery")) {
            cv.box(ob.x, ob.y, fx, fy, 1.6, 0.7, rgb(126, 92, 60), 1.0);
        } else if (has(t.id, "buffer")) {
            cv.box(ob.x, ob.y, fx, fy, 0.4, 1.3, rgb(170, 44, 40), 1.0);
        } else if (has(t.id, "clothesline_bare")) {
            cv.box(ob.x, ob.y, fx, fy, 2.3, 0.06, rgb(120, 110, 96), 1.0); // the line; what hangs on it is its own object
        } else if (has(t.id, "washing") || has(t.id, "clothesline")) {
            cv.box(ob.x, ob.y, fx, fy, 2.0, 0.16, rgb(246, 246, 242), 1.0);
        } else if (has(t.id, "person")) {
            cv.disc(ob.x, ob.y, 0.42, rgb(250, 240, 220), 1.0);
            cv.disc(ob.x, ob.y, 0.3, (ob.o->variant & 3) == 0 ? rgb(150, 50, 60) : ((ob.o->variant & 3) == 1 ? rgb(60, 60, 110) : rgb(70, 60, 50)), 1.0);
        } else {
            cv.box(ob.x, ob.y, fx, fy, 0.7, 0.4, rgb(118, 86, 58), 1.0);
        }
    }

    // ---- Buildings --------------------------------------------------------------
    for (const Obj& ob : objs) {
        const ObjectType& t = *ob.t;
        if ((t.flags & kObjBlocks) == 0 || (t.flags & kObjOnWater) != 0) continue;
        double hx = 0;
        double hy = 0;
        footprint(ob, hx, hy);
        const u32 v = hash3(ob.o->variant, static_cast<u32>(ob.o->x_mm), static_cast<u32>(ob.o->y_mm));
        const double tint = 0.9 + 0.2 * ((v & 255) / 255.0);
        if (has(t.id, "windmill")) {
            cv.disc(ob.x, ob.y, 4.6, rgb(214, 204, 180), 1.0);
            cv.disc(ob.x - 0.6, ob.y - 0.4, 3.2, rgb(240, 236, 224), 1.0);
            cv.disc(ob.x, ob.y, 1.9, rgb(70, 66, 64), 1.0);
            for (const double ang : {0.6, 0.6 + 1.5708}) {
                const double ax = std::cos(ang) * 10.5;
                const double ay = std::sin(ang) * 10.5;
                cv.capsule(ob.x - ax, ob.y - ay, ob.x + ax, ob.y + ay, 0.55, rgb(246, 244, 236), 1.0);
                cv.capsule(ob.x - ax, ob.y - ay, ob.x + ax, ob.y + ay, 0.12, rgb(120, 100, 80), 1.0);
            }
            continue;
        }
        if (has(t.id, "water_tower")) {
            cv.disc(ob.x, ob.y, 2.5, rgb(120, 70, 52), 1.0);
            cv.disc(ob.x, ob.y, 2.1, rgb(70, 110, 120), 1.0);
            continue;
        }
        if (has(t.id, "coal_stage")) {
            cv.rect(ob.x - 3.3, ob.y - 2.5, ob.x + 3.3, ob.y + 2.5, rgb(140, 96, 76), 1.0);
            cv.rect(ob.x - 2.6, ob.y - 1.8, ob.x + 2.6, ob.y + 1.8, rgb(40, 38, 40), 1.0);
            continue;
        }
        Col roof = scalec(rgb(196, 104, 66), tint); // clay tile
        if (has(t.id, "church") || has(t.id, "station") || has(t.id, "signal_box") || has(t.id, "school") || has(t.id, "villa") || has(t.id, "watermill") || (v >> 8) % 6 == 0)
            roof = scalec(rgb(98, 110, 130), tint); // slate
        if (has(t.id, "barn") || has(t.id, "shed") || has(t.id, "smithy")) roof = scalec(rgb(150, 86, 60), tint);
        const double inset = 0.9;
        const double x0 = ob.x - hx + inset;
        const double x1 = ob.x + hx - inset;
        const double y0 = ob.y - hy + inset;
        const double y1 = ob.y + hy - inset;
        // Garden or yard under the house, then the roof with a lit and a shaded slope.
        const bool ridge_x = (x1 - x0) >= (y1 - y0) ? !(has(t.id, "cottage") && (v & 0x1000) != 0 && hx == hy) : false;
        double bx0 = x0;
        double bx1 = x1;
        double by0 = y0;
        double by1 = y1;
        if (t.fp_w == 1 && t.fp_h == 1 && !has(t.id, "smithy") && !has(t.id, "shed")) { // houses do not fill their plot
            if (ridge_x) { by0 += 0.9; by1 -= 0.5; }
            else { bx0 += 0.7; bx1 -= 0.7; }
        }
        cv.rect(bx0, by0, bx1, by1, scalec(roof, 0.78), 1.0);
        if (ridge_x) cv.rect(bx0, by0, bx1, (by0 + by1) / 2, scalec(roof, 1.08), 1.0);
        else cv.rect(bx0, by0, (bx0 + bx1) / 2, by1, scalec(roof, 1.08), 1.0);
        if (ridge_x) cv.rect(bx0, (by0 + by1) / 2 - 0.12, bx1, (by0 + by1) / 2 + 0.12, scalec(roof, 0.6), 1.0);
        else cv.rect((bx0 + bx1) / 2 - 0.12, by0, (bx0 + bx1) / 2 + 0.12, by1, scalec(roof, 0.6), 1.0);
        cv.rect(bx0 + 1.0, by1 - 1.3, bx0 + 1.8, by1 - 0.5, rgb(150, 82, 60), 1.0); // a chimney
        if (has(t.id, "church")) {
            // The tower with its spire at the west or south end.
            const bool tall_y = hy > hx;
            const double tx = tall_y ? ob.x : x0 + 2.6;
            const double ty = tall_y ? y0 + 2.6 : ob.y;
            cv.box_shadow(tx - 2.4, ty - 2.4, tx + 2.4, ty + 2.4, 30);
            cv.rect(tx - 2.6, ty - 2.6, tx + 2.6, ty + 2.6, rgb(206, 196, 170), 1.0);
            cv.disc(tx, ty, 2.0, rgb(98, 110, 130), 1.0);
            cv.disc(tx - 0.4, ty - 0.2, 1.0, rgb(140, 152, 170), 1.0);
        }
        if (has(t.id, "station_building")) {
            // The canopy on the front (the side that faces the platform).
            const double fy2 = (ob.o->rot == 0) ? -1.0 : (ob.o->rot == 2 ? 1.0 : 0.0);
            const double fx2 = (ob.o->rot == 1) ? 1.0 : (ob.o->rot == 3 ? -1.0 : 0.0);
            cv.box(ob.x + fx2 * (hx - 1.2), ob.y + fy2 * (hy - 1.2), fy2 != 0 ? 1.0 : 0.0, fy2 != 0 ? 0.0 : 1.0, (fy2 != 0 ? hx : hy) - 1.5, 1.4, rgb(232, 224, 200), 1.0);
        }
    }

    // ---- Trees, last: they stand over everything else ------------------------------
    std::sort(objs.begin(), objs.end(), [](const Obj& a, const Obj& b) { return a.y > b.y; });
    for (const Obj& ob : objs) {
        const ObjectType& t = *ob.t;
        if (t.category != ObjCategory::Nature || (t.flags & kObjEdge) != 0 || has(t.id, "haystack")) continue;
        if (has(t.id, "rock")) {
            cv.disc(ob.x + 0.12, ob.y - 0.1, ob.r + 0.1, rgb(60, 58, 52), 0.35);
            cv.disc(ob.x, ob.y, ob.r, rgb(170, 164, 146), 1.0);
            cv.disc(ob.x - ob.r * 0.2, ob.y + ob.r * 0.2, ob.r * 0.55, rgb(196, 190, 172), 1.0);
            continue;
        }
        const u32 v = hash3(ob.o->variant, static_cast<u32>(ob.o->x_mm), 7);
        const double tint = 0.92 + 0.16 * ((v & 255) / 255.0);
        Col c = rgb(72, 128, 54);
        if (has(t.id, "beech")) c = rgb(66, 124, 60);
        else if (has(t.id, "lime")) c = rgb(104, 152, 66);
        else if (has(t.id, "lily")) c = rgb(118, 170, 110);
        else if (has(t.id, "birch")) c = rgb(124, 168, 82);
        else if (has(t.id, "spruce")) c = rgb(36, 82, 62);
        else if (has(t.id, "pine")) c = rgb(50, 96, 68);
        else if (has(t.id, "willow")) c = rgb(146, 174, 78);
        else if (has(t.id, "poplar")) c = rgb(92, 148, 70);
        else if (has(t.id, "apple")) c = rgb(236, 208, 212);
        else if (has(t.id, "bush")) c = rgb(84, 132, 62);
        else if (has(t.id, "reeds")) c = rgb(150, 160, 90);
        c = scalec(c, tint);
        cv.disc(ob.x, ob.y, ob.r, scalec(c, 0.74), 1.0);
        cv.disc(ob.x - ob.r * 0.14, ob.y - ob.r * 0.08, ob.r * 0.82, c, 1.0);
        cv.disc(ob.x - ob.r * 0.34, ob.y - ob.r * 0.16, ob.r * 0.42, scalec(c, 1.16), 1.0);
    }
}

void Renderer::frame(const Snapshot& snap, double alpha, Image& out) const {
    std::vector<unsigned char> work = bg_;
    Canvas cv;
    cv.w = cw_;
    cv.h = ch_;
    cv.px = work.data();
    cv.x0 = view_.x0;
    cv.y1 = view_.y1;
    cv.scale = view_.ppm * view_.ss;
    const Map& map = snap.map->map;
    const Content& content = *snap.map->content;
    TrainPose pose;
    for (const TrainView& tv : snap.trains) {
        pose_train(map, content, tv, alpha, pose);
        for (const VehiclePose& v : pose.vehicles) { // shadows first
            const VehicleType& vt = content.vehicles[v.type];
            cv.box(v.body.pos.x + kShadowX * 1.6, v.body.pos.y + kShadowY * 1.6, v.body.forward.x, v.body.forward.y, vt.length_mm / 2000.0 - 0.25, 1.3,
                   rgb(20, 26, 40), 0.3);
        }
        for (const VehiclePose& v : pose.vehicles) {
            const VehicleType& vt = content.vehicles[v.type];
            const double hl = vt.length_mm / 2000.0 - 0.3;
            const double fx = v.body.forward.x;
            const double fy = v.body.forward.y;
            const double x = v.body.pos.x;
            const double y = v.body.pos.y;
            switch (vt.role) {
            case VehicleRole::Loco:
                cv.box(x, y, fx, fy, hl, 1.3, rgb(30, 34, 34), 1.0);
                cv.box(x - fx * 0.3, y - fy * 0.3, fx, fy, hl - 1.2, 1.05, rgb(34, 92, 58), 1.0);
                cv.disc(x + fx * (hl - 1.1), y + fy * (hl - 1.1), 0.75, rgb(24, 24, 26), 1.0); // chimney end
                cv.disc(x + fx * (hl - 3.2), y + fy * (hl - 3.2), 0.55, rgb(214, 170, 80), 1.0); // dome
                cv.box(x - fx * (hl - 1.2), y - fy * (hl - 1.2), fx, fy, 1.1, 1.3, rgb(26, 70, 46), 1.0); // cab
                break;
            case VehicleRole::Tender:
                cv.box(x, y, fx, fy, hl, 1.3, rgb(34, 92, 58), 1.0);
                cv.box(x, y, fx, fy, hl - 0.8, 0.85, rgb(28, 28, 30), 1.0);
                break;
            case VehicleRole::Coach:
            case VehicleRole::Brake:
                if (vt.length_mm > 12000) {
                    cv.box(x, y, fx, fy, hl, 1.35, rgb(120, 34, 42), 1.0);
                    cv.box(x, y, fx, fy, hl - 0.3, 1.0, rgb(226, 218, 196), 1.0);
                    cv.box(x, y, fx, fy, hl - 0.3, 0.3, rgb(196, 188, 168), 1.0);
                } else {
                    cv.box(x, y, fx, fy, hl, 1.25, rgb(96, 56, 44), 1.0);
                    cv.box(x, y, fx, fy, hl - 0.4, 0.9, rgb(132, 124, 116), 1.0);
                }
                break;
            default:
                cv.box(x, y, fx, fy, hl, 1.25, rgb(104, 88, 70), 1.0);
                if (vt.id.find("coal") != std::string::npos) cv.box(x, y, fx, fy, hl - 0.4, 0.9, rgb(34, 32, 34), 1.0);
                else cv.box(x, y, fx, fy, hl - 0.3, 0.95, rgb(150, 140, 126), 1.0);
                break;
            }
        }
    }
    // Box-filter the supersampled canvas down.
    out.w = out_w_;
    out.h = out_h_;
    out.rgb.assign(static_cast<std::size_t>(out_w_) * static_cast<std::size_t>(out_h_) * 3, 0);
    const int ss = view_.ss;
    for (int y = 0; y < out_h_; ++y) {
        for (int x = 0; x < out_w_; ++x) {
            unsigned sum[3] = {0, 0, 0};
            for (int j = 0; j < ss; ++j) {
                const unsigned char* p = work.data() + (static_cast<std::size_t>(y * ss + j) * static_cast<std::size_t>(cw_) + static_cast<std::size_t>(x * ss)) * 3;
                for (int i = 0; i < ss; ++i) {
                    sum[0] += p[i * 3];
                    sum[1] += p[i * 3 + 1];
                    sum[2] += p[i * 3 + 2];
                }
            }
            unsigned char* o = out.rgb.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(out_w_) + static_cast<std::size_t>(x)) * 3;
            const unsigned n = static_cast<unsigned>(ss * ss);
            o[0] = static_cast<unsigned char>(sum[0] / n);
            o[1] = static_cast<unsigned char>(sum[1] / n);
            o[2] = static_cast<unsigned char>(sum[2] / n);
        }
    }
}

bool write_png(const char* path, const Image& img) { return stbi_write_png(path, img.w, img.h, 3, img.rgb.data(), img.w * 3) != 0; }

void make_sheet(const std::vector<Image>& frames, int cols, Image& out) {
    if (frames.empty()) return;
    const int fw = frames[0].w;
    const int fh = frames[0].h;
    const int gap = 4;
    const int rows = (static_cast<int>(frames.size()) + cols - 1) / cols;
    out.w = cols * fw + (cols - 1) * gap;
    out.h = rows * fh + (rows - 1) * gap;
    out.rgb.assign(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 3, 255);
    for (std::size_t k = 0; k < frames.size(); ++k) {
        const int ox = static_cast<int>(k % static_cast<std::size_t>(cols)) * (fw + gap);
        const int oy = static_cast<int>(k / static_cast<std::size_t>(cols)) * (fh + gap);
        for (int y = 0; y < fh; ++y)
            std::memcpy(out.rgb.data() + (static_cast<std::size_t>(oy + y) * static_cast<std::size_t>(out.w) + static_cast<std::size_t>(ox)) * 3,
                        frames[k].rgb.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(fw) * 3, static_cast<std::size_t>(fw) * 3);
    }
}


// ---- The oblique view ------------------------------------------------------------
// The map from the game camera's side: looking north-east along the diagonal of the
// tile grid, tilted down, orthographic. Everything is a simple solid (boxes, cones,
// blobs) at its true size, drawn with a depth buffer. It is for judging composition:
// what stands in front of what, where the eye goes, which lines are too straight.
namespace {

const double kLightX = -0.757; // towards the sun: west-north-west, 35 degrees up
const double kLightY = 0.313;
const double kLightZ = 0.574;

struct Ob {
    int w = 0;
    int h = 0;
    double s = 1;      // canvas pixels per metre
    double ox = 0;     // canvas position of the world origin
    double oy = 0;
    double sp = 0.643; // sine and cosine of the tilt
    double cp = 0.766;
    std::vector<unsigned char> px;
    std::vector<float> depth;

    void project(double x, double y, double z, double& sx, double& sy, double& d) const {
        const double right = (x - y) * 0.70710678;
        const double fwd = (x + y) * 0.70710678;
        sx = ox + right * s;
        sy = oy - (fwd * sp + z * cp) * s;
        d = fwd * cp - z * sp;
    }
    void pixel(int ix, int iy, double d, Col c, double a, bool write) {
        if (ix < 0 || iy < 0 || ix >= w || iy >= h) return;
        const std::size_t i = static_cast<std::size_t>(iy) * static_cast<std::size_t>(w) + static_cast<std::size_t>(ix);
        if (d > depth[i]) return;
        if (write) depth[i] = static_cast<float>(d);
        unsigned char* p = px.data() + i * 3;
        const float f = static_cast<float>(a);
        p[0] = static_cast<unsigned char>(std::clamp(p[0] + (c.r - p[0]) * f, 0.0f, 255.0f));
        p[1] = static_cast<unsigned char>(std::clamp(p[1] + (c.g - p[1]) * f, 0.0f, 255.0f));
        p[2] = static_cast<unsigned char>(std::clamp(p[2] + (c.b - p[2]) * f, 0.0f, 255.0f));
    }
    void tri(const Vec3& a, const Vec3& b, const Vec3& c, Col col, double alpha = 1.0, double bias = 0.0) {
        double ax, ay, ad, bx, by, bd, cx, cy, cd;
        project(a.x, a.y, a.z, ax, ay, ad);
        project(b.x, b.y, b.z, bx, by, bd);
        project(c.x, c.y, c.z, cx, cy, cd);
        const double area = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay);
        if (std::fabs(area) < 1e-9) return;
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min({ax, bx, cx}))));
        const int x1 = std::min(w - 1, static_cast<int>(std::ceil(std::max({ax, bx, cx}))));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min({ay, by, cy}))));
        const int y1 = std::min(h - 1, static_cast<int>(std::ceil(std::max({ay, by, cy}))));
        for (int iy = y0; iy <= y1; ++iy) {
            for (int ix = x0; ix <= x1; ++ix) {
                const double qx = ix + 0.5;
                const double qy = iy + 0.5;
                const double w0 = ((bx - qx) * (cy - qy) - (cx - qx) * (by - qy)) / area;
                const double w1 = ((cx - qx) * (ay - qy) - (ax - qx) * (cy - qy)) / area;
                const double w2 = 1.0 - w0 - w1;
                if (w0 < -0.001 || w1 < -0.001 || w2 < -0.001) continue;
                pixel(ix, iy, w0 * ad + w1 * bd + w2 * cd - bias, col, alpha, alpha >= 1.0);
            }
        }
    }
    void quad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, Col col, double alpha = 1.0, double bias = 0.0) {
        tri(a, b, c, col, alpha, bias);
        tri(a, c, d, col, alpha, bias);
    }
    static double lit(double nx, double ny, double nz) { return 0.58 + 0.56 * std::max(0.0, nx * kLightX + ny * kLightY + nz * kLightZ); }
    // An upright box: centre, unit forward, half length along it, half width across, from z0 up.
    void box(double cx, double cy, double z0, double fx, double fy, double hl, double hw, double height, Col side, Col top) {
        const double rx = fy;
        const double ry = -fx;
        const Vec3 c[4] = {{cx - fx * hl - rx * hw, cy - fy * hl - ry * hw, z0}, {cx + fx * hl - rx * hw, cy + fy * hl - ry * hw, z0},
                           {cx + fx * hl + rx * hw, cy + fy * hl + ry * hw, z0}, {cx - fx * hl + rx * hw, cy - fy * hl + ry * hw, z0}};
        const double nx[4] = {-rx, fx, rx, -fx};
        const double ny[4] = {-ry, fy, ry, -fy};
        for (int k = 0; k < 4; ++k) {
            if (nx[k] + ny[k] > 0) continue; // faces away from the camera
            const Vec3& a = c[k];
            const Vec3& b = c[(k + 1) & 3];
            quad(a, b, Vec3{b.x, b.y, z0 + height}, Vec3{a.x, a.y, z0 + height}, scalec(side, lit(nx[k], ny[k], 0)));
        }
        quad(Vec3{c[0].x, c[0].y, z0 + height}, Vec3{c[1].x, c[1].y, z0 + height}, Vec3{c[2].x, c[2].y, z0 + height}, Vec3{c[3].x, c[3].y, z0 + height}, scalec(top, lit(0, 0, 1)));
    }
    // A gable roof over the same rectangle: the ridge runs along forward.
    void roof(double cx, double cy, double z0, double fx, double fy, double hl, double hw, double rise, Col col) {
        const double rx = fy;
        const double ry = -fx;
        const Vec3 e0{cx - fx * hl - rx * hw, cy - fy * hl - ry * hw, z0};
        const Vec3 e1{cx + fx * hl - rx * hw, cy + fy * hl - ry * hw, z0};
        const Vec3 e2{cx + fx * hl + rx * hw, cy + fy * hl + ry * hw, z0};
        const Vec3 e3{cx - fx * hl + rx * hw, cy - fy * hl + ry * hw, z0};
        const Vec3 r0{cx - fx * hl, cy - fy * hl, z0 + rise};
        const Vec3 r1{cx + fx * hl, cy + fy * hl, z0 + rise};
        const double k = rise / std::hypot(rise, hw);
        const double m = hw / std::hypot(rise, hw);
        quad(e0, e1, r1, r0, scalec(col, lit(-rx * k, -ry * k, m)));
        quad(e3, e2, r1, r0, scalec(col, lit(rx * k, ry * k, m)));
        tri(e0, e3, r0, scalec(col, 0.8 * lit(-fx, -fy, 0)));
        tri(e1, e2, r1, scalec(col, 0.8 * lit(fx, fy, 0)));
    }
    // A cone or pyramid standing on a square base.
    void cone(double cx, double cy, double z0, double r, double height, Col col) {
        const Vec3 tip{cx, cy, z0 + height};
        const double ang[5] = {0.4, 1.97, 3.54, 5.11, 6.68};
        for (int k = 0; k < 4; ++k) {
            const double am = (ang[k] + ang[k + 1]) / 2;
            tri(Vec3{cx + r * std::cos(ang[k]), cy + r * std::sin(ang[k]), z0}, Vec3{cx + r * std::cos(ang[k + 1]), cy + r * std::sin(ang[k + 1]), z0}, tip,
                scalec(col, lit(std::cos(am) * 0.9, std::sin(am) * 0.9, 0.44)));
        }
    }
    // A rounded mass (a tree crown, a bush, a haystack): horizontal radius a, vertical half height c, centre given.
    void blob(double x, double y, double z, double a, double c, Col col) {
        double sx, sy, d;
        project(x, y, z, sx, sy, d);
        const double rx = a * s;
        const double ry = std::hypot(c * cp, a * sp) * s;
        for (int iy = static_cast<int>(sy - ry); iy <= static_cast<int>(sy + ry) + 1; ++iy) {
            for (int ix = static_cast<int>(sx - rx); ix <= static_cast<int>(sx + rx) + 1; ++ix) {
                const double u = (ix + 0.5 - sx) / rx;
                const double v = (iy + 0.5 - sy) / ry;
                const double q = u * u + v * v;
                if (q > 1.0) continue;
                // Lit from the upper left, darker underneath and to the right.
                const double shade = 0.74 + 0.34 * std::clamp(-0.62 * u - 0.6 * v + 0.35 * std::sqrt(1.0 - q), -1.0, 1.0);
                pixel(ix, iy, d - a * 0.6 * std::sqrt(1.0 - q), scalec(col, shade), 1.0, true);
            }
        }
    }
    // A soft shadow on the ground, thrown east-south-east.
    void shadow(const Terrain& terrain, double x, double y, double r, double reach) {
        const double cx = x + 0.924 * reach;
        const double cy = y - 0.383 * reach;
        Vec3 ring[8];
        for (int k = 0; k < 8; ++k) {
            const double px2 = cx + r * std::cos(k * 0.7854);
            const double py2 = cy + r * std::sin(k * 0.7854);
            ring[k] = Vec3{px2, py2, terrain.height(px2, py2) + 0.25};
        }
        const Vec3 mid{cx, cy, terrain.height(cx, cy) + 0.25};
        for (int k = 0; k < 8; ++k) tri(mid, ring[k], ring[(k + 1) & 7], rgb(18, 26, 44), 0.26, 0.4);
    }
};

Col land_colour(const Map& map, const Terrain& terrain, double wx, double wy, double& z, bool& water) {
    const double map_w = map.width() * kTileM;
    const double map_h = map.height() * kTileM;
    z = terrain.height(wx, wy);
    const double zx = terrain.height(wx + 0.4, wy);
    const double zy = terrain.height(wx, wy + 0.4);
    const Vec3 n = unit3(Vec3{-(zx - z) / 0.4, -(zy - z) / 0.4, 1.0});
    const double shade = std::clamp(0.30 + 1.25 * (n.x * kLightX + n.y * kLightY + n.z * kLightZ), 0.5, 1.45);
    water = false;
    Col c{};
    if (wx >= 0 && wy >= 0 && wx < map_w && wy < map_h) {
        const int tx = static_cast<int>(wx / kTileM);
        const int ty = static_cast<int>(wy / kTileM);
        const Tile& t = map.tile(tx, ty);
        Ground g = static_cast<Ground>(t.ground);
        if (g == Ground::RoadCobble || g == Ground::LaneDirt) {
            const double half = g == Ground::RoadCobble ? 2.7 : 1.8;
            const double lx = wx - (tx + 0.5) * kTileM;
            const double ly = wy - (ty + 0.5) * kTileM;
            double best = std::hypot(lx, ly);
            for (int e = 0; e < 4; ++e) {
                const int nx = tx + kEdgeDx[e];
                const int ny = ty + kEdgeDy[e];
                if (map.has_tile(nx, ny) && !is_road_like(static_cast<Ground>(map.tile(nx, ny).ground))) continue;
                const double along = lx * kEdgeDx[e] + ly * kEdgeDy[e];
                const double across = -lx * kEdgeDy[e] + ly * kEdgeDx[e];
                best = std::min(best, along >= 0 ? std::fabs(across) : std::hypot(along, across));
            }
            if (best > half) g = Ground::Grass;
        }
        if (g == Ground::Water && z < t.water_level - 0.02) {
            const double deep = t.water_level - z;
            c = mixc(rgb(88, 156, 150), rgb(30, 98, 110), deep / 1.6);
            if (deep < 0.12) c = mixc(c, rgb(214, 226, 214), 0.5);
            z = t.water_level;
            water = true;
            return scalec(c, 0.97 + 0.06 * value_noise(wx / 3.0, wy / 3.0, 3));
        }
        c = ground_colour(g, t.ground_var, wx, wy);
        // The viewer's own help: pasture, meadow and young corn are different greens.
        if (g == Ground::Pasture) c = mixc(c, rgb(150, 178, 96), 0.5);
        if (g == Ground::Meadow) c = mixc(c, rgb(120, 170, 84), 0.3);
        c = scalec(c, 0.94 + 0.012 * ((t.ground_var >> 4) & 15));
    } else {
        const Backdrop& b = map.backdrop;
        Ground g = Ground::Grass;
        if (b.cell_mm > 0 && b.w > 0) {
            const int bx = std::clamp(static_cast<int>(std::lround((wx * 1000.0 - b.origin_x_mm) / b.cell_mm)), 0, b.w - 1);
            const int by = std::clamp(static_cast<int>(std::lround((wy * 1000.0 - b.origin_y_mm) / b.cell_mm)), 0, b.h - 1);
            g = static_cast<Ground>(b.cover[static_cast<std::size_t>(by) * static_cast<std::size_t>(b.w) + static_cast<std::size_t>(bx)]);
        }
        c = mixc(ground_colour(g, 0, wx, wy), rgb(176, 184, 160), 0.4);
        if (g == Ground::Water) c = rgb(84, 136, 136);
    }
    return scalec(c, shade * (0.92 + 0.006 * z) * (0.96 + 0.08 * value_noise(wx / 1.7, wy / 1.7, 1)));
}

} // namespace

void render_oblique(const Snapshot& snap, const ViewOptions& view, Image& out) {
    const Map& map = snap.map->map;
    const Content& content = *snap.map->content;
    Terrain terrain;
    terrain.build(map);
    TrackGeometry geo;
    GeometryOptions gopt;
    gopt.straight_step_m = 1.0;
    gopt.curve_step_m = 0.5;
    build_track_geometry(map, &terrain, gopt, geo);

    const double map_w = map.width() * kTileM;
    const double map_h = map.height() * kTileM;
    double vx0 = -view.margin_m;
    double vy0 = -view.margin_m;
    double vx1 = map_w + view.margin_m;
    double vy1 = map_h + view.margin_m;
    const bool cropped = view.x1 > view.x0 && view.y1 > view.y0;
    if (cropped) {
        vx0 = view.x0;
        vy0 = view.y0;
        vx1 = view.x1;
        vy1 = view.y1;
    }
    Ob ob;
    ob.s = view.ppm * view.ss;
    // The canvas covers the view rectangle as the camera sees it, with room for what stands on it.
    double sx0 = 1e9, sx1 = -1e9, sy0 = 1e9, sy1 = -1e9;
    for (int k = 0; k < 8; ++k) {
        double sx, sy, d;
        ob.project((k & 1) != 0 ? vx1 : vx0, (k & 2) != 0 ? vy1 : vy0, (k & 4) != 0 ? 34.0 : 0.0, sx, sy, d);
        sx0 = std::min(sx0, sx);
        sx1 = std::max(sx1, sx);
        sy0 = std::min(sy0, sy);
        sy1 = std::max(sy1, sy);
    }
    ob.ox = -sx0;
    ob.oy = -sy0;
    ob.w = static_cast<int>(sx1 - sx0) + 1;
    ob.h = static_cast<int>(sy1 - sy0) + 1;
    ob.px.assign(static_cast<std::size_t>(ob.w) * static_cast<std::size_t>(ob.h) * 3, 236);
    ob.depth.assign(static_cast<std::size_t>(ob.w) * static_cast<std::size_t>(ob.h), 1e30f);

    // ---- Land and water ------------------------------------------------------------
    // Outside a cropped view the land is still drawn (it may stand in front), a little further out.
    const double pad = cropped ? 60.0 : 0.0;
    const double step = std::max(0.5, 1.6 / ob.s * 2.0);
    for (double y = vy0 - pad; y < vy1 + pad; y += step) {
        for (double x = vx0 - pad; x < vx1 + pad; x += step) {
            double z = 0;
            bool wet = false;
            const Col c = land_colour(map, terrain, x + step / 2, y + step / 2, z, wet);
            const auto hz = [&](double px2, double py2) { return wet ? z : terrain.height(px2, py2); };
            ob.quad(Vec3{x, y, hz(x, y)}, Vec3{x + step, y, hz(x + step, y)}, Vec3{x + step, y + step, hz(x + step, y + step)}, Vec3{x, y + step, hz(x, y + step)}, c);
        }
    }

    struct Obj {
        const MapObject* o;
        const ObjectType* t;
        double x, y, z, fx, fy; // position, ground height, unit front direction
    };
    std::vector<Obj> objs;
    for (u32 i = 0; i < map.objects.slot_count(); ++i) {
        if (!map.objects.alive_at(i)) continue;
        const MapObject& o = map.objects.at(i);
        const ObjectType& t = content.objects[o.type];
        const double yaw = ((o.rot & 3) * 90.0 + o.fine * (90.0 / 64.0)) * kPiD / 180.0;
        const double x = o.x_mm / 1000.0;
        const double y = o.y_mm / 1000.0;
        double z = terrain.height(x, y);
        if ((t.flags & kObjOnWater) != 0 && map.has_tile(static_cast<int>(x / kTileM), static_cast<int>(y / kTileM))) {
            const Tile& tile = map.tile(static_cast<int>(x / kTileM), static_cast<int>(y / kTileM));
            if (static_cast<Ground>(tile.ground) == Ground::Water) z = std::max(z, static_cast<double>(tile.water_level));
        }
        objs.push_back({&o, &t, x, y, z, std::sin(yaw), -std::cos(yaw)}); // yaw 0: the front faces south
    }

    // ---- Shadows -----------------------------------------------------------------------
    for (const Obj& b : objs) {
        const ObjectType& t = *b.t;
        if ((t.flags & kObjEdge) != 0 || (t.flags & kObjOnWater) != 0) continue;
        if ((t.flags & kObjBlocks) != 0) ob.shadow(terrain, b.x, b.y, std::max(t.fp_w, t.fp_h) * 3.2, t.height_m * 0.45 + 2.0);
        else if (t.category == ObjCategory::Nature && t.radius_dm > 12) ob.shadow(terrain, b.x, b.y, t.radius_dm / 10.0 * 0.95, t.radius_dm / 10.0 * 0.5 + t.height_m * 0.5);
    }

    // ---- Track, bridges, platforms --------------------------------------------------------
    const auto covered = [&](const RailSample& sm) { return sm.layer == kLayerTunnel && terrain.height(sm.pos.x, sm.pos.y) - sm.pos.z > 2.0; };
    for (const CentreLine& line : geo.lines) {
        for (std::size_t i = 1; i < line.samples.size(); ++i) {
            const RailSample& a = line.samples[i - 1];
            const RailSample& b = line.samples[i];
            if (covered(a) && covered(b)) continue;
            const double len = std::hypot(b.pos.x - a.pos.x, b.pos.y - a.pos.y);
            if (len < 1e-9) continue;
            const double ux = (b.pos.x - a.pos.x) / len;
            const double uy = (b.pos.y - a.pos.y) / len;
            const auto strip = [&](double off, double hw, double lift, Col c) {
                ob.quad(Vec3{a.pos.x - uy * (off - hw), a.pos.y + ux * (off - hw), a.pos.z + lift}, Vec3{a.pos.x - uy * (off + hw), a.pos.y + ux * (off + hw), a.pos.z + lift},
                        Vec3{b.pos.x - uy * (off + hw), b.pos.y + ux * (off + hw), b.pos.z + lift}, Vec3{b.pos.x - uy * (off - hw), b.pos.y + ux * (off - hw), b.pos.z + lift}, c, 1.0, 0.3);
            };
            const bool bridge = a.layer == kLayerBridge && b.layer == kLayerBridge;
            if (bridge) {
                // The deck, its two flanks down to the springing, and a pier at every tile boundary.
                strip(0.0, 3.1, 0.0, rgb(176, 166, 146));
                for (const double side : {-3.1, 3.1}) {
                    const Vec3 p0{a.pos.x - uy * side, a.pos.y + ux * side, a.pos.z + 1.0};
                    const Vec3 p1{b.pos.x - uy * side, b.pos.y + ux * side, b.pos.z + 1.0};
                    ob.quad(p0, p1, Vec3{p1.x, p1.y, p1.z - 2.6}, Vec3{p0.x, p0.y, p0.z - 2.6}, scalec(rgb(196, 184, 160), Ob::lit(-uy * side / 3.1, ux * side / 3.1, 0)));
                }
                const double along = std::fabs(ux) > 0.5 ? a.pos.x : a.pos.y;
                const double next = std::fabs(ux) > 0.5 ? b.pos.x : b.pos.y;
                if (std::floor(along / kTileM) != std::floor(next / kTileM)) {
                    const double ground = std::min(terrain.height(a.pos.x, a.pos.y), a.pos.z - 1.6);
                    ob.box(a.pos.x, a.pos.y, ground - 1.0, ux, uy, 0.9, 3.0, a.pos.z - 1.5 - ground + 1.0, rgb(190, 178, 154), rgb(190, 178, 154));
                }
            }
            strip(0.0, 2.5, 0.12, rgb(150, 141, 128));
            strip(-0.72, 0.16, 0.3, rgb(60, 62, 70));
            strip(0.72, 0.16, 0.3, rgb(60, 62, 70));
        }
    }
    for (int ty = 0; ty < map.height(); ++ty) {
        for (int tx = 0; tx < map.width(); ++tx) {
            const Tile& t = map.tile(tx, ty);
            if (t.station == 0 || (t.flags & (kTilePlatformA | kTilePlatformB)) == 0) continue;
            const bool ew = t.track == piece_bit(kPieceEW);
            const double cx = (tx + 0.5) * kTileM;
            const double cy = (ty + 0.5) * kTileM;
            const double z = terrain.height(cx, cy);
            for (int side = 0; side < 2; ++side) {
                if ((t.flags & (side == 0 ? kTilePlatformA : kTilePlatformB)) == 0) continue;
                const double off = (side == 0 ? -1.0 : 1.0) * 2.775;
                ob.box(cx + (ew ? 0 : off), cy + (ew ? off : 0), z, ew ? 1.0 : 0.0, ew ? 0.0 : 1.0, 4.0, 1.225, 1.4, rgb(170, 158, 140), rgb(204, 196, 180));
            }
        }
    }

    // ---- Objects ---------------------------------------------------------------------------
    for (const Obj& b : objs) {
        const ObjectType& t = *b.t;
        const std::string& id = t.id;
        const u32 v = hash3(b.o->variant, static_cast<u32>(b.o->x_mm), static_cast<u32>(b.o->y_mm));
        const double tint = 0.9 + 0.2 * ((v & 255) / 255.0);
        if ((t.flags & kObjEdge) != 0) {
            const double fx = -b.fy; // it runs east-west at rotation 0 and is turned from there
            const double fy = b.fx;
            if (has(id, "hedge")) ob.box(b.x, b.y, b.z, fx, fy, has(id, "gap") ? 2.6 : 4.0, 0.6, has(id, "8m_b") ? 2.2 : 1.6, scalec(rgb(58, 104, 52), tint), scalec(rgb(84, 134, 66), tint));
            else if (has(id, "wall") || has(id, "gate")) ob.box(b.x, b.y, b.z, fx, fy, 4.0, 0.3, 1.2, has(id, "brick") ? rgb(168, 104, 80) : rgb(176, 170, 156), rgb(200, 194, 180));
            else ob.box(b.x, b.y, b.z, fx, fy, 4.0, 0.12, 1.0, has(id, "picket") ? rgb(236, 232, 220) : rgb(150, 128, 100), rgb(236, 232, 220));
            continue;
        }
        if ((t.flags & kObjBlocks) != 0) {
            const bool turned = (b.o->rot & 1) != 0;
            const double hx = (turned ? t.fp_h : t.fp_w) * kTileM / 2.0;
            const double hy = (turned ? t.fp_w : t.fp_h) * kTileM / 2.0;
            if (has(id, "bridge_road")) {
                ob.box(b.x, b.y, b.z - 1.0, 0, 1, hy, 2.6, 1.9, rgb(170, 160, 142), rgb(186, 178, 162));
                continue;
            }
            if (has(id, "windmill")) {
                ob.box(b.x, b.y, b.z, 1, 0, 3.4, 3.4, 5.0, rgb(214, 204, 184), rgb(214, 204, 184));
                ob.box(b.x, b.y, b.z + 5.0, 1, 0, 2.9, 2.9, 5.0, rgb(226, 218, 200), rgb(226, 218, 200));
                ob.box(b.x, b.y, b.z + 10.0, 1, 0, 2.4, 2.4, 4.0, rgb(236, 230, 214), rgb(90, 80, 74));
                ob.cone(b.x, b.y, b.z + 14.0, 2.9, 2.6, rgb(84, 76, 72));
                // The sails: a cross in the plane facing the front.
                const double sx = b.x + b.fx * 3.0;
                const double sy = b.y + b.fy * 3.0;
                for (const double ang : {0.5, 2.07}) {
                    const double ax = -b.fy * std::cos(ang) * 10.5;
                    const double ay = b.fx * std::cos(ang) * 10.5;
                    const double az = std::sin(ang) * 10.5;
                    const double wx2 = -b.fy * std::cos(ang + 1.5708) * 0.9;
                    const double wy2 = b.fx * std::cos(ang + 1.5708) * 0.9;
                    const double wz2 = std::sin(ang + 1.5708) * 0.9;
                    ob.quad(Vec3{sx - ax - wx2, sy - ay - wy2, b.z + 13.6 - az - wz2}, Vec3{sx + ax - wx2, sy + ay - wy2, b.z + 13.6 + az - wz2}, Vec3{sx + ax + wx2, sy + ay + wy2, b.z + 13.6 + az + wz2},
                            Vec3{sx - ax + wx2, sy - ay + wy2, b.z + 13.6 - az + wz2}, rgb(246, 244, 236));
                }
                continue;
            }
            if (has(id, "water_tower")) {
                ob.box(b.x, b.y, b.z, 1, 0, 1.6, 1.6, 6.5, rgb(150, 92, 70), rgb(150, 92, 70));
                ob.box(b.x, b.y, b.z + 6.5, 1, 0, 2.6, 2.6, 3.0, rgb(120, 70, 52), rgb(84, 120, 126));
                continue;
            }
            if (has(id, "coal_stage")) {
                ob.box(b.x, b.y, b.z, 1, 0, 3.3, 2.5, 1.8, rgb(140, 96, 76), rgb(44, 42, 44));
                continue;
            }
            Col roof = scalec(rgb(196, 104, 66), tint); // clay tile
            if (has(id, "church") || has(id, "station") || has(id, "signal_box") || has(id, "school") || has(id, "villa") || (v >> 8) % 6 == 0) roof = scalec(rgb(98, 110, 130), tint);
            if (has(id, "barn") || has(id, "shed") || has(id, "smithy") || has(id, "hut")) roof = scalec(rgb(150, 86, 60), tint);
            Col wall = (v >> 12) % 3 == 0 ? rgb(232, 222, 196) : ((v >> 12) % 3 == 1 ? rgb(176, 108, 84) : rgb(214, 190, 150));
            if (has(id, "church")) wall = rgb(206, 196, 170);
            if (has(id, "barn") || has(id, "shed") || has(id, "hut")) wall = rgb(120, 92, 70);
            // The house stands a little inside its plot; its ridge runs along the longer side, or along the street.
            const double inset = (t.fp_w == 1 && t.fp_h == 1) ? (has(id, "terrace") || has(id, "shop") ? 0.5 : 1.3) : 0.9;
            const bool ridge_x = hx != hy ? hx > hy : std::fabs(b.fy) > 0.5;
            const double hl = (ridge_x ? hx : hy) - (has(id, "terrace") || has(id, "shop") ? 0.1 : inset);
            const double hw = (ridge_x ? hy : hx) - inset - 0.4;
            const double wall_h = t.height_m * (has(id, "church") ? 0.3 : 0.55);
            ob.box(b.x, b.y, b.z, ridge_x ? 1 : 0, ridge_x ? 0 : 1, hl, hw, wall_h, wall, roof);
            ob.roof(b.x, b.y, b.z + wall_h, ridge_x ? 1 : 0, ridge_x ? 0 : 1, hl + 0.3, hw + 0.4, t.height_m * (has(id, "church") ? 0.2 : 0.42), roof);
            if (has(id, "church")) { // the tower with its spire stands at the end away from the front
                const double tx = b.x - b.fx * (ridge_x ? hl - 2.6 : 0.0);
                const double ty = b.y - b.fy * (ridge_x ? 0.0 : hl - 2.6);
                ob.box(tx, ty, b.z, 1, 0, 2.6, 2.6, 17.0, rgb(206, 196, 170), rgb(206, 196, 170));
                ob.cone(tx, ty, b.z + 17.0, 3.4, 14.0, rgb(98, 110, 130));
            } else {
                ob.box(b.x + (ridge_x ? hl * 0.6 : 0), b.y + (ridge_x ? 0 : hl * 0.6), b.z + wall_h, 1, 0, 0.45, 0.45, t.height_m * 0.42 + 1.4, rgb(150, 82, 60), rgb(60, 50, 48)); // a chimney
            }
            continue;
        }
        const double r = t.radius_dm / 10.0;
        if (t.category == ObjCategory::Nature) {
            if (has(id, "spruce") || has(id, "pine")) {
                const Col c = scalec(has(id, "pine") ? rgb(58, 104, 70) : rgb(34, 80, 60), tint);
                ob.box(b.x, b.y, b.z, 1, 0, 0.3, 0.3, t.height_m * 0.3, rgb(96, 70, 52), rgb(96, 70, 52));
                ob.cone(b.x, b.y, b.z + t.height_m * (has(id, "pine") ? 0.4 : 0.14), r * (has(id, "pine") ? 0.85 : 0.8), t.height_m * (has(id, "pine") ? 0.6 : 0.86), c);
            } else if (has(id, "tree")) {
                Col c = rgb(74, 130, 56);
                if (has(id, "beech")) c = rgb(66, 124, 60);
                else if (has(id, "lime")) c = rgb(104, 152, 66);
                else if (has(id, "birch")) c = rgb(128, 172, 86);
                else if (has(id, "willow")) c = rgb(150, 178, 82);
                else if (has(id, "poplar")) c = rgb(92, 148, 70);
                else if (has(id, "apple")) c = rgb(238, 212, 216);
                const double trunk = has(id, "willow") || has(id, "apple") ? t.height_m * 0.18 : t.height_m * 0.3;
                const double half = (t.height_m - trunk) / 2.0;
                ob.box(b.x, b.y, b.z, 1, 0, 0.3, 0.3, trunk + half * 0.6, rgb(96, 70, 52), rgb(96, 70, 52));
                ob.blob(b.x, b.y, b.z + trunk + half, r, half, scalec(c, tint));
            } else if (has(id, "bush")) ob.blob(b.x, b.y, b.z + 0.8, r, 0.9, scalec(rgb(84, 132, 62), tint));
            else if (has(id, "reeds")) ob.blob(b.x, b.y, b.z + 0.7, 0.6, 0.9, scalec(rgb(156, 164, 92), tint));
            else if (has(id, "lily")) ob.blob(b.x, b.y, b.z + 0.05, 0.8, 0.05, rgb(118, 170, 110));
            else if (has(id, "rock")) ob.blob(b.x, b.y, b.z + (has(id, "rock_a") ? 0.1 : 0.3), has(id, "rock_a") ? 0.55 : (has(id, "rock_b") ? 1.15 : 1.8), has(id, "rock_a") ? 0.28 : (has(id, "rock_b") ? 0.8 : 1.1), scalec(rgb(176, 170, 152), tint));
            else if (has(id, "haystack")) ob.blob(b.x, b.y, b.z + 1.7, 2.2, 1.9, scalec(rgb(216, 184, 104), tint));
            continue;
        }
        // Life and props.
        if (has(id, "person")) {
            static const Col kCoats[] = {rgb(52, 56, 84), rgb(96, 60, 48), rgb(124, 40, 48), rgb(70, 88, 70), rgb(196, 188, 170), rgb(40, 40, 44), rgb(150, 110, 60), rgb(90, 110, 150)};
            const double tall = has(id, "child") ? 1.15 : (has(id, "seated") || has(id, "driver") ? 1.3 : 1.72);
            ob.box(b.x, b.y, b.z, 1, 0, 0.3, 0.3, tall - 0.3, kCoats[v & 7], kCoats[v & 7]);
            ob.box(b.x, b.y, b.z + tall - 0.3, 1, 0, 0.2, 0.2, 0.3, rgb(232, 196, 170), (v & 8) != 0 ? rgb(60, 44, 36) : rgb(210, 190, 140));
        } else if (has(id, "cow")) ob.box(b.x, b.y, b.z + 0.5, b.fx, b.fy, 1.15, 0.4, 0.9, has(id, "brown") ? rgb(124, 80, 52) : rgb(238, 236, 228), has(id, "brown") ? rgb(124, 80, 52) : rgb(238, 236, 228));
        else if (has(id, "horse")) ob.box(b.x, b.y, b.z + 0.7, b.fx, b.fy, 1.2, 0.36, 1.0, has(id, "horse_c") ? rgb(150, 148, 142) : rgb(96, 62, 42), has(id, "horse_c") ? rgb(172, 170, 164) : rgb(110, 72, 50));
        else if (has(id, "dog")) ob.box(b.x, b.y, b.z, b.fx, b.fy, 0.45, 0.14, 0.5, rgb(38, 38, 42), rgb(232, 230, 224));
        else if (has(id, "hen")) ob.box(b.x, b.y, b.z, b.fx, b.fy, 0.2, 0.12, 0.3, rgb(150, 98, 60), rgb(166, 112, 70));
        else if (has(id, "rook") || has(id, "starling")) ob.box(b.x, b.y, b.z, b.fx, b.fy, has(id, "rook") ? 0.22 : 0.12, 0.1, 0.2, rgb(22, 22, 26), rgb(34, 34, 40));
        else if (has(id, "sheep")) ob.box(b.x, b.y, b.z + 0.3, b.fx, b.fy, 0.6, 0.32, 0.6, rgb(236, 232, 218), rgb(244, 242, 230));
        else if (has(id, "duck")) ob.box(b.x, b.y, b.z, b.fx, b.fy, 0.25, 0.15, 0.25, rgb(246, 246, 240), rgb(246, 246, 240));
        else if (has(id, "boat") || has(id, "punt")) ob.box(b.x, b.y, b.z, b.fx, b.fy, 2.2, 0.7, 0.5, rgb(130, 88, 56), rgb(196, 168, 124));
        else if (has(id, "jetty")) ob.box(b.x, b.y, b.z, b.fx, b.fy, 2.1, 0.8, 0.6, rgb(130, 104, 78), rgb(160, 132, 100));
        else if (has(id, "weir")) ob.box(b.x, b.y, b.z - 1.2, -b.fy, b.fx, 4.0, has(id, "end") ? 1.0 : 0.6, has(id, "end") ? 2.2 : 1.3, rgb(150, 144, 130), rgb(226, 236, 232));
        else if (has(id, "goods_shed")) {
            ob.box(b.x, b.y, b.z, b.fx, b.fy, 7.5, 3.6, 5.2, rgb(160, 96, 70), rgb(120, 84, 66));
            ob.roof(b.x, b.y, b.z + 5.2, b.fx, b.fy, 7.9, 4.0, 2.8, rgb(104, 112, 128));
        } else if (has(id, "footbridge")) {
            const double ux = -b.fy; // it spans along its X axis
            const double uy = b.fx;
            ob.box(b.x, b.y, b.z + 5.0, ux, uy, 8.0, 1.2, 1.2, rgb(214, 208, 190), rgb(170, 156, 132));
            for (const double end : {-7.2, 7.2}) ob.box(b.x + ux * end, b.y + uy * end, b.z, ux, uy, 0.7, 1.2, 5.0, rgb(196, 188, 168), rgb(196, 188, 168));
        } else if (has(id, "crossing_deck")) ob.box(b.x, b.y, b.z + 0.3, 1, 0, 3.0, 3.0, 0.2, rgb(140, 112, 84), rgb(150, 122, 92));
        else if (has(id, "crossing_gate")) ob.box(b.x - b.fy * 1.5, b.y + b.fx * 1.5, b.z, -b.fy, b.fx, 1.5, 0.08, 1.3, rgb(246, 244, 236), rgb(206, 44, 40));
        else if (has(id, "telegraph")) ob.box(b.x, b.y, b.z, 1, 0, 0.14, 0.14, 8.0, rgb(84, 62, 46), rgb(84, 62, 46));
        else if (has(id, "signal")) {
            ob.box(b.x, b.y, b.z, 1, 0, 0.14, 0.14, 7.0, rgb(236, 236, 230), rgb(236, 236, 230));
            ob.box(b.x - b.fy * 0.7, b.y + b.fx * 0.7, b.z + 6.0, -b.fy, b.fx, 0.7, 0.1, 0.4, rgb(206, 44, 40), rgb(206, 44, 40));
        } else if (has(id, "lamp")) {
            ob.box(b.x, b.y, b.z, 1, 0, 0.09, 0.09, 3.0, rgb(40, 44, 44), rgb(40, 44, 44));
            ob.box(b.x, b.y, b.z + 3.0, 1, 0, 0.22, 0.22, 0.4, rgb(250, 236, 170), rgb(250, 236, 170));
        } else if (has(id, "crane")) ob.box(b.x, b.y, b.z, 1, 0, 0.25, 0.25, 4.0, rgb(52, 70, 60), rgb(52, 70, 60));
        else if (has(id, "stall")) {
            ob.box(b.x, b.y, b.z, -b.fy, b.fx, 1.9, 1.1, 0.9, rgb(126, 92, 60), rgb(196, 150, 90));
            ob.roof(b.x, b.y, b.z + 2.0, -b.fy, b.fx, 2.1, 1.3, 0.5, (b.o->variant & 1) != 0 ? rgb(196, 70, 60) : rgb(236, 226, 196));
        } else if (has(id, "cart") || has(id, "wagon_delivery") || has(id, "carriage")) ob.box(b.x - b.fx * 0.8, b.y - b.fy * 0.8, b.z + 0.7, b.fx, b.fy, 2.2, 0.85, 1.3, rgb(126, 92, 60), has(id, "hay") ? rgb(216, 184, 104) : rgb(222, 212, 186));
        else if (has(id, "well")) ob.box(b.x, b.y, b.z, 1, 0, 1.1, 1.1, 1.0, rgb(160, 154, 142), rgb(60, 110, 120));
        else if (has(id, "clothesline_bare")) ob.box(b.x, b.y, b.z + 1.8, -b.fy, b.fx, 2.3, 0.03, 0.06, rgb(120, 110, 96), rgb(150, 140, 124)); // the line; the washing is its own object
        else if (has(id, "clothesline") || has(id, "washing")) ob.box(b.x, b.y, b.z + 1.0, -b.fy, b.fx, 2.0, 0.05, 0.9, rgb(244, 244, 240), rgb(244, 244, 240));
        else if (has(id, "bench")) ob.box(b.x, b.y, b.z, -b.fy, b.fx, 0.9, 0.3, 0.5, rgb(70, 96, 70), rgb(84, 110, 84));
        else if (has(id, "postbox")) ob.box(b.x, b.y, b.z, 1, 0, 0.25, 0.25, 1.5, rgb(196, 40, 36), rgb(196, 40, 36));
        else if (has(id, "buffer")) ob.box(b.x, b.y, b.z, 1, 0, 1.3, 0.4, 1.2, rgb(170, 44, 40), rgb(170, 44, 40));
        else if (has(id, "churns")) ob.box(b.x, b.y, b.z, b.fx, b.fy, 0.6, 0.4, 0.8, rgb(170, 176, 180), rgb(190, 196, 200));
        else if (has(id, "lever") || has(id, "post") || has(id, "signpost")) ob.box(b.x, b.y, b.z, 1, 0, 0.1, 0.1, has(id, "signpost") ? 2.6 : 1.0, rgb(236, 236, 230), rgb(236, 236, 230));
        else ob.box(b.x, b.y, b.z, b.fx, b.fy, 0.8, 0.5, 0.9, rgb(132, 100, 70), rgb(156, 124, 90));
    }

    // ---- Trains ----------------------------------------------------------------------------
    TrainPose pose;
    for (const TrainView& tv : snap.trains) {
        pose_train(map, content, tv, 1.0, pose);
        for (const VehiclePose& vp : pose.vehicles) {
            const VehicleType& vt = content.vehicles[vp.type];
            const double hl = vt.length_mm / 2000.0 - 0.3;
            const double fx = vp.body.forward.x;
            const double fy = vp.body.forward.y;
            const double x = vp.body.pos.x;
            const double y = vp.body.pos.y;
            const double z = vp.body.pos.z;
            switch (vt.role) {
            case VehicleRole::Loco:
                ob.box(x, y, z, fx, fy, hl, 1.3, 1.3, rgb(30, 34, 34), rgb(30, 34, 34));
                ob.box(x + fx * 1.0, y + fy * 1.0, z + 1.3, fx, fy, hl - 1.6, 0.95, 1.5, rgb(34, 92, 58), rgb(40, 104, 66));
                ob.box(x - fx * (hl - 1.3), y - fy * (hl - 1.3), z + 1.3, fx, fy, 1.2, 1.3, 2.2, rgb(26, 70, 46), rgb(40, 44, 44));
                ob.box(x + fx * (hl - 1.2), y + fy * (hl - 1.2), z + 2.8, fx, fy, 0.3, 0.3, 1.0, rgb(24, 24, 26), rgb(24, 24, 26));
                break;
            case VehicleRole::Tender: ob.box(x, y, z, fx, fy, hl, 1.3, 2.7, rgb(34, 92, 58), rgb(28, 28, 30)); break;
            case VehicleRole::Coach:
            case VehicleRole::Brake:
                if (vt.length_mm > 12000) {
                    ob.box(x, y, z + 0.4, fx, fy, hl, 1.35, 1.3, rgb(120, 34, 42), rgb(120, 34, 42));
                    ob.box(x, y, z + 1.7, fx, fy, hl, 1.35, 1.4, rgb(226, 218, 196), rgb(150, 150, 150));
                } else ob.box(x, y, z + 0.4, fx, fy, hl, 1.25, 2.6, rgb(96, 56, 44), rgb(132, 124, 116));
                break;
            default: ob.box(x, y, z + 0.4, fx, fy, hl, 1.25, vt.id.find("coal") != std::string::npos ? 1.6 : 2.6, rgb(104, 88, 70), vt.id.find("coal") != std::string::npos ? rgb(34, 32, 34) : rgb(150, 140, 126)); break;
            }
        }
    }

    // Box-filter the supersampled canvas down.
    const int ss = view.ss;
    out.w = ob.w / ss;
    out.h = ob.h / ss;
    out.rgb.assign(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 3, 0);
    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            unsigned sum[3] = {0, 0, 0};
            for (int j = 0; j < ss; ++j) {
                const unsigned char* p = ob.px.data() + (static_cast<std::size_t>(y * ss + j) * static_cast<std::size_t>(ob.w) + static_cast<std::size_t>(x * ss)) * 3;
                for (int i = 0; i < ss; ++i) {
                    sum[0] += p[i * 3];
                    sum[1] += p[i * 3 + 1];
                    sum[2] += p[i * 3 + 2];
                }
            }
            unsigned char* o = out.rgb.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(out.w) + static_cast<std::size_t>(x)) * 3;
            const unsigned n = static_cast<unsigned>(ss * ss);
            o[0] = static_cast<unsigned char>(sum[0] / n);
            o[1] = static_cast<unsigned char>(sum[1] / n);
            o[2] = static_cast<unsigned char>(sum[2] / n);
        }
    }
}

} // namespace simview
