// Presentation maths. Everything under wb::present may use floating point,
// because nothing in it is ever read by the simulation: the simulation does
// not include these headers (tests/check_sources.cmake enforces that).
//
// Presentation units: metres, x east, y north, z up, origin at the map's
// south-west corner at height level 0.
#pragma once

#include "wb/types.h"

namespace wb::present {

struct Vec2 {
    double x = 0;
    double y = 0;
};

struct Vec3 {
    double x = 0;
    double y = 0;
    double z = 0;
};

constexpr double kTileM = 8.0;
constexpr double kPiD = 3.14159265358979323846;
// Height of the rail top above the track base (the terrain surface under the
// track, or the bridge deck). Matches docs/art/asset-contract.md.
constexpr double kRailTopM = 0.45;

inline Vec3 add3(Vec3 a, Vec3 b) { return Vec3{a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 sub3(Vec3 a, Vec3 b) { return Vec3{a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 mul3(Vec3 a, double s) { return Vec3{a.x * s, a.y * s, a.z * s}; }
inline double dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross3(Vec3 a, Vec3 b) { return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 unit3(Vec3 a); // (0, 0, 1) for a zero vector

} // namespace wb::present
