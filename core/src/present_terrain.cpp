// Smooth terrain. Presentation only: floating point is allowed here and
// nothing in this file is ever read by the simulation.
//
// Method:
//  1. Corner heights become real numbers. Corners that something is built on
//     (track, stations, buildings, water, roads, paving) keep their exact
//     level. The others are relaxed towards their neighbours by at most
//     0.45 m, which removes the terraces that whole-metre levels would
//     otherwise leave on gentle slopes.
//  2. Each corner gets a gradient along x and along y by monotone cubic
//     interpolation (Fritsch and Carlson): zero where the slope changes sign
//     or meets level land, so level tiles stay exactly level and nothing
//     overshoots.
//  3. Each tile is a bicubic Hermite patch through its corner heights and
//     gradients (zero twist). Neighbouring patches share corner data, so the
//     surface and its normals are continuous everywhere.
#include "wb/present/terrain.h"

#include <algorithm>
#include <cmath>

#include "wb/track.h"

namespace wb::present {

Vec3 unit3(Vec3 a) {
    const double len = std::sqrt(dot3(a, a));
    if (len < 1e-12) return Vec3{0, 0, 1};
    return mul3(a, 1.0 / len);
}

namespace terrain_impl {

constexpr double kRelaxLimitM = 0.45;
constexpr int kRelaxPasses = 3;
constexpr double kEdgeBlendM = 96.0;   // beyond the map edge the land blends into the backdrop over this distance
constexpr double kTrenchFloorM = 2.7;  // half width of the level floor of a tunnel approach cut
constexpr double kTrenchWallM = 0.6;   // width over which the cut wall rises to the natural ground

double pchip(double d0, double d1) {
    if (d0 * d1 <= 0.0) return 0.0;
    return 2.0 * d0 * d1 / (d0 + d1);
}

double smoothstep(double t) {
    if (t <= 0.0) return 0.0;
    if (t >= 1.0) return 1.0;
    return t * t * (3.0 - 2.0 * t);
}

bool pins_corners(const Tile& t) {
    if (t.track != 0 || t.station != 0 || (t.flags & kTileBlocked) != 0) return true;
    switch (static_cast<Ground>(t.ground)) {
    case Ground::Water:
    case Ground::RoadCobble:
    case Ground::LaneDirt:
    case Ground::Paving:
    case Ground::Gravel: return true;
    default: break;
    }
    return false;
}

// Catmull-Rom through four equally spaced values, t in [0, 1] between p1 and p2.
double catmull(double p0, double p1, double p2, double p3, double t) {
    const double a = -0.5 * p0 + 1.5 * p1 - 1.5 * p2 + 0.5 * p3;
    const double b = p0 - 2.5 * p1 + 2.0 * p2 - 0.5 * p3;
    const double c = -0.5 * p0 + 0.5 * p2;
    return ((a * t + b) * t + c) * t + p1;
}

} // namespace terrain_impl

void Terrain::build(const Map& map) {
    w_ = map.width();
    h_ = map.height();
    const std::size_t corners = static_cast<std::size_t>(w_ + 1) * static_cast<std::size_t>(h_ + 1);
    z_.assign(corners, 0.0f);
    gx_.assign(corners, 0.0f);
    gy_.assign(corners, 0.0f);
    tunnel_axis_.assign(map.tile_count(), 0);
    tunnel_level_.assign(map.tile_count(), 0);
    compute(map, 0, 0, w_, h_);
    backdrop_ = map.backdrop;
}

bool Terrain::update(const Map& now, const Map& older) {
    const Backdrop& a = now.backdrop;
    const Backdrop& b = backdrop_;
    const bool same_backdrop = a.cell_mm == b.cell_mm && a.origin_x_mm == b.origin_x_mm && a.origin_y_mm == b.origin_y_mm && a.w == b.w && a.h == b.h &&
                               a.height_dm == b.height_dm && a.cover == b.cover;
    if (z_.empty() || now.width() != w_ || now.height() != h_ || older.width() != w_ || older.height() != h_ || !same_backdrop) {
        build(now);
        return true;
    }
    // A changed tile or corner moves the surface up to kRelaxPasses + 2 corners away.
    const int reach = terrain_impl::kRelaxPasses + 3;
    bool any = false;
    for (i32 cy = 0; cy < now.chunks_y(); ++cy)
        for (i32 cx = 0; cx < now.chunks_x(); ++cx) {
            if (now.chunk_unchanged(older, cx, cy)) continue;
            any = true;
            const int x0 = cx * kMapChunk;
            const int y0 = cy * kMapChunk;
            compute(now, std::max(0, x0 - reach), std::max(0, y0 - reach), std::min(w_, x0 + kMapChunk + reach), std::min(h_, y0 + kMapChunk + reach));
        }
    return any;
}

bool Terrain::refresh_chunk(const Map& now, int cx, int cy) {
    const Backdrop& a = now.backdrop;
    const Backdrop& b = backdrop_;
    if (z_.empty() || now.width() != w_ || now.height() != h_ || !(a.cell_mm == b.cell_mm && a.origin_x_mm == b.origin_x_mm && a.origin_y_mm == b.origin_y_mm &&
                                                                    a.w == b.w && a.h == b.h && a.height_dm == b.height_dm && a.cover == b.cover))
        return false;
    if (cx < 0 || cy < 0 || cx >= now.chunks_x() || cy >= now.chunks_y()) return false;
    const int reach = terrain_impl::kRelaxPasses + 3;  // as update()
    const int x0 = cx * kMapChunk;
    const int y0 = cy * kMapChunk;
    compute(now, std::max(0, x0 - reach), std::max(0, y0 - reach), std::min(w_, x0 + kMapChunk + reach), std::min(h_, y0 + kMapChunk + reach));
    return true;
}

// The surface for the corners [wx0, wx1] x [wy0, wy1] (and the tiles between them), worked out over
// a window wide enough that they come out exactly as a build of the whole map gives them.
void Terrain::compute(const Map& map, int wx0, int wy0, int wx1, int wy1) {
    using namespace terrain_impl;
    const int margin = kRelaxPasses + 4;
    const int X0 = std::max(0, wx0 - margin);
    const int Y0 = std::max(0, wy0 - margin);
    const int X1 = std::min(w_, wx1 + margin);
    const int Y1 = std::min(h_, wy1 + margin);
    const int W = X1 - X0 + 1;
    const auto li = [&](int x, int y) { return static_cast<std::size_t>(y - Y0) * static_cast<std::size_t>(W) + static_cast<std::size_t>(x - X0); };
    const std::size_t n = static_cast<std::size_t>(W) * static_cast<std::size_t>(Y1 - Y0 + 1);
    std::vector<double> z(n, 0.0);
    std::vector<double> gx(n, 0.0);
    std::vector<double> gy(n, 0.0);
    std::vector<u8> pinned(n, 0);
    for (int y = Y0; y <= Y1; ++y) {
        for (int x = X0; x <= X1; ++x) {
            z[li(x, y)] = map.corner(x, y);
            // The map's edge stays put; so does the window's (it is far enough out not to matter).
            if (x == 0 || y == 0 || x == w_ || y == h_ || x == X0 || y == Y0 || x == X1 || y == Y1) pinned[li(x, y)] = 1;
        }
    }
    for (int y = Y0; y < Y1; ++y) {
        for (int x = X0; x < X1; ++x) {
            const Tile& t = map.tile(x, y);
            if (x >= wx0 && x < wx1 + 1 && y >= wy0 && y < wy1 + 1 && x < w_ && y < h_) {
                tunnel_axis_[map.tile_index(x, y)] = t.tunnel;
                tunnel_level_[map.tile_index(x, y)] = t.tunnel_level;
            }
            if (!pins_corners(t)) continue;
            pinned[li(x, y)] = 1;
            pinned[li(x + 1, y)] = 1;
            pinned[li(x, y + 1)] = 1;
            pinned[li(x + 1, y + 1)] = 1;
        }
    }

    // 1. Relax the free corners.
    const std::vector<double> exact = z;
    std::vector<double> prev;
    for (int pass = 0; pass < kRelaxPasses; ++pass) {
        prev = z;
        for (int y = Y0 + 1; y < Y1; ++y) {
            for (int x = X0 + 1; x < X1; ++x) {
                const std::size_t i = li(x, y);
                if (pinned[i] != 0) continue;
                const double avg = (4.0 * prev[i] + 2.0 * (prev[li(x - 1, y)] + prev[li(x + 1, y)] + prev[li(x, y - 1)] + prev[li(x, y + 1)]) +
                                    prev[li(x - 1, y - 1)] + prev[li(x + 1, y - 1)] + prev[li(x - 1, y + 1)] + prev[li(x + 1, y + 1)]) /
                                   16.0;
                double delta = avg - exact[i];
                if (delta > kRelaxLimitM) delta = kRelaxLimitM;
                if (delta < -kRelaxLimitM) delta = -kRelaxLimitM;
                z[i] = exact[i] + delta;
            }
        }
    }

    // 2. Monotone gradients. At the map edge the gradient across the edge is
    //    zero, so the land meets the backdrop blend without a crease.
    for (int y = Y0; y <= Y1; ++y) {
        for (int x = X0; x <= X1; ++x) {
            const std::size_t i = li(x, y);
            if (x > X0 && x < X1) gx[i] = pchip((z[i] - z[li(x - 1, y)]) / kTileM, (z[li(x + 1, y)] - z[i]) / kTileM);
            if (y > Y0 && y < Y1) gy[i] = pchip((z[i] - z[li(x, y - 1)]) / kTileM, (z[li(x, y + 1)] - z[i]) / kTileM);
        }
    }

    // Track on a ramp: the gradient along the track is the ramp's own where the
    // ramp continues into the next tile, and zero where it meets level track,
    // a bridge, a tunnel or the end of the line. RouteCurve uses the same rule,
    // so the ground and the track agree.
    for (int y = Y0; y < Y1; ++y) {
        for (int x = X0; x < X1; ++x) {
            const Tile& t = map.tile(x, y);
            if (t.track == 0) continue;
            const SlopeKind kind = map.slope(x, y).kind;
            if (kind == SlopeKind::Flat || kind == SlopeKind::Uneven) continue;
            const bool ns = kind == SlopeKind::RampN || kind == SlopeKind::RampS;
            const double slope = (kind == SlopeKind::RampN || kind == SlopeKind::RampE) ? 1.0 / kTileM : -1.0 / kTileM;
            const auto continues = [&](int nx, int ny) {
                return map.has_tile(nx, ny) && map.tile(nx, ny).track == t.track && map.slope(nx, ny).kind == kind;
            };
            if (ns) {
                const double lo = continues(x, y - 1) ? slope : 0.0;
                const double hi = continues(x, y + 1) ? slope : 0.0;
                gy[li(x, y)] = lo;
                gy[li(x + 1, y)] = lo;
                gy[li(x, y + 1)] = hi;
                gy[li(x + 1, y + 1)] = hi;
            } else {
                const double lo = continues(x - 1, y) ? slope : 0.0;
                const double hi = continues(x + 1, y) ? slope : 0.0;
                gx[li(x, y)] = lo;
                gx[li(x, y + 1)] = lo;
                gx[li(x + 1, y)] = hi;
                gx[li(x + 1, y + 1)] = hi;
            }
        }
    }
    for (int y = std::max(wy0, Y0); y <= std::min(wy1, Y1); ++y)
        for (int x = std::max(wx0, X0); x <= std::min(wx1, X1); ++x) {
            z_[ci(x, y)] = static_cast<float>(z[li(x, y)]);
            gx_[ci(x, y)] = static_cast<float>(gx[li(x, y)]);
            gy_[ci(x, y)] = static_cast<float>(gy[li(x, y)]);
        }
}

bool Terrain::same_surface(const Terrain& o) const {
    return w_ == o.w_ && h_ == o.h_ && z_ == o.z_ && gx_ == o.gx_ && gy_ == o.gy_ && tunnel_axis_ == o.tunnel_axis_ && tunnel_level_ == o.tunnel_level_;
}

double Terrain::patch(double x, double y) const {
    double fx = x / kTileM;
    double fy = y / kTileM;
    if (fx < 0.0) fx = 0.0;
    if (fy < 0.0) fy = 0.0;
    if (fx > w_) fx = w_;
    if (fy > h_) fy = h_;
    int i = static_cast<int>(fx);
    int j = static_cast<int>(fy);
    if (i >= w_) i = w_ - 1;
    if (j >= h_) j = h_ - 1;
    const double u = fx - i;
    const double v = fy - j;
    const double hu0 = (2.0 * u - 3.0) * u * u + 1.0;
    const double hu1 = 1.0 - hu0;
    const double gu0 = ((u - 2.0) * u + 1.0) * u * kTileM;
    const double gu1 = (u - 1.0) * u * u * kTileM;
    const double hv0 = (2.0 * v - 3.0) * v * v + 1.0;
    const double hv1 = 1.0 - hv0;
    const double gv0 = ((v - 2.0) * v + 1.0) * v * kTileM;
    const double gv1 = (v - 1.0) * v * v * kTileM;
    const std::size_t c00 = ci(i, j);
    const std::size_t c10 = ci(i + 1, j);
    const std::size_t c01 = ci(i, j + 1);
    const std::size_t c11 = ci(i + 1, j + 1);
    return hv0 * (hu0 * z_[c00] + hu1 * z_[c10] + gu0 * gx_[c00] + gu1 * gx_[c10]) + hv1 * (hu0 * z_[c01] + hu1 * z_[c11] + gu0 * gx_[c01] + gu1 * gx_[c11]) +
           gv0 * (hu0 * gy_[c00] + hu1 * gy_[c10]) + gv1 * (hu0 * gy_[c01] + hu1 * gy_[c11]);
}

double Terrain::backdrop(double x, double y) const {
    const Backdrop& b = backdrop_;
    double fx = (x * 1000.0 - b.origin_x_mm) / b.cell_mm;
    double fy = (y * 1000.0 - b.origin_y_mm) / b.cell_mm;
    if (fx < 0.0) fx = 0.0;
    if (fy < 0.0) fy = 0.0;
    if (fx > b.w - 1) fx = b.w - 1;
    if (fy > b.h - 1) fy = b.h - 1;
    int i = static_cast<int>(fx);
    int j = static_cast<int>(fy);
    if (i > b.w - 2) i = b.w - 2;
    if (j > b.h - 2) j = b.h - 2;
    const double u = fx - i;
    const double v = fy - j;
    const auto at = [&](int cx, int cy) {
        if (cx < 0) cx = 0;
        if (cy < 0) cy = 0;
        if (cx > b.w - 1) cx = b.w - 1;
        if (cy > b.h - 1) cy = b.h - 1;
        return b.height_dm[static_cast<std::size_t>(cy) * static_cast<std::size_t>(b.w) + static_cast<std::size_t>(cx)] * 0.1;
    };
    double rows[4];
    for (int r = 0; r < 4; ++r)
        rows[r] = terrain_impl::catmull(at(i - 1, j - 1 + r), at(i, j - 1 + r), at(i + 1, j - 1 + r), at(i + 2, j - 1 + r), u);
    return terrain_impl::catmull(rows[0], rows[1], rows[2], rows[3], v);
}

double Terrain::natural_height(double x, double y) const {
    if (w_ == 0) return 0.0;
    const double inside = patch(x, y);
    const double mx = width_m();
    const double my = depth_m();
    const double dx = x < 0.0 ? -x : (x > mx ? x - mx : 0.0);
    const double dy = y < 0.0 ? -y : (y > my ? y - my : 0.0);
    if ((dx == 0.0 && dy == 0.0) || backdrop_.cell_mm <= 0 || backdrop_.w < 2 || backdrop_.h < 2) return inside;
    const double d = std::sqrt(dx * dx + dy * dy);
    const double k = terrain_impl::smoothstep(d / terrain_impl::kEdgeBlendM);
    return inside + (backdrop(x, y) - inside) * k;
}

double Terrain::height(double x, double y) const {
    using namespace terrain_impl;
    const double natural = natural_height(x, y);
    if (x < 0.0 || y < 0.0 || x >= width_m() || y >= depth_m()) return natural;
    const int i = static_cast<int>(x / kTileM);
    const int j = static_cast<int>(y / kTileM);
    const std::size_t ti = static_cast<std::size_t>(j) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(i);
    const u8 axis = tunnel_axis_[ti];
    if (axis == kAxisNone) return natural;
    // A tunnel close under the surface: an open cut down to the track.
    const double level = tunnel_level_[ti];
    const double cx = axis == kAxisNS ? (i + 0.5) * kTileM : x;
    const double cy = axis == kAxisNS ? y : (j + 0.5) * kTileM;
    if (natural <= level || natural_height(cx, cy) >= level + kTunnelBoreM) return natural;
    const double lateral = axis == kAxisNS ? std::fabs(x - cx) : std::fabs(y - cy);
    return level + (natural - level) * smoothstep((lateral - kTrenchFloorM) / kTrenchWallM);
}

Vec3 Terrain::normal(double x, double y) const {
    const double e = 0.2;
    const double dzdx = (height(x + e, y) - height(x - e, y)) / (2.0 * e);
    const double dzdy = (height(x, y + e) - height(x, y - e)) / (2.0 * e);
    return unit3(Vec3{-dzdx, -dzdy, 1.0});
}

void Terrain::sample_grid(double x0, double y0, double step, int nx, int ny, float* heights, float* normals) const {
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            const double x = x0 + i * step;
            const double y = y0 + j * step;
            const std::size_t k = static_cast<std::size_t>(j) * static_cast<std::size_t>(nx) + static_cast<std::size_t>(i);
            heights[k] = static_cast<float>(height(x, y));
            if (normals != nullptr) {
                const Vec3 n = normal(x, y);
                normals[k * 3] = static_cast<float>(n.x);
                normals[k * 3 + 1] = static_cast<float>(n.y);
                normals[k * 3 + 2] = static_cast<float>(n.z);
            }
        }
    }
}

bool Terrain::tile_is_level(int x, int y) const {
    if (x < 0 || y < 0 || x >= w_ || y >= h_) return false;
    const std::size_t c[4] = {ci(x, y), ci(x + 1, y), ci(x, y + 1), ci(x + 1, y + 1)};
    for (const std::size_t k : c)
        if (z_[k] != z_[c[0]] || gx_[k] != 0.0 || gy_[k] != 0.0) return false;
    return true;
}

} // namespace wb::present
