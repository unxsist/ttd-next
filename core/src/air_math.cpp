// Integer angles and the airport layout parser (docs/mechanics/18-aircraft-and-airports.md).
#include <cstring>

#include "wb/air.h"
#include "wb/content.h"
#include "wb/text.h"

namespace wb {

namespace air_impl {

// sin(i / 256 * 90 degrees) * 16384, i = 0..256.
constexpr i16 kSinQ14[257] = {
    0, 101, 201, 302, 402, 503, 603, 704, 804, 904, 1005, 1105, 1205, 1306, 1406, 1506,
    1606, 1706, 1806, 1906, 2006, 2105, 2205, 2305, 2404, 2503, 2603, 2702, 2801, 2900, 2999, 3098,
    3196, 3295, 3393, 3492, 3590, 3688, 3786, 3883, 3981, 4078, 4176, 4273, 4370, 4467, 4563, 4660,
    4756, 4852, 4948, 5044, 5139, 5235, 5330, 5425, 5520, 5614, 5708, 5803, 5897, 5990, 6084, 6177,
    6270, 6363, 6455, 6547, 6639, 6731, 6823, 6914, 7005, 7096, 7186, 7276, 7366, 7456, 7545, 7635,
    7723, 7812, 7900, 7988, 8076, 8163, 8250, 8337, 8423, 8509, 8595, 8680, 8765, 8850, 8935, 9019,
    9102, 9186, 9269, 9352, 9434, 9516, 9598, 9679, 9760, 9841, 9921, 10001, 10080, 10159, 10238, 10316,
    10394, 10471, 10549, 10625, 10702, 10778, 10853, 10928, 11003, 11077, 11151, 11224, 11297, 11370, 11442, 11514,
    11585, 11656, 11727, 11797, 11866, 11935, 12004, 12072, 12140, 12207, 12274, 12340, 12406, 12472, 12537, 12601,
    12665, 12729, 12792, 12854, 12916, 12978, 13039, 13100, 13160, 13219, 13279, 13337, 13395, 13453, 13510, 13567,
    13623, 13678, 13733, 13788, 13842, 13896, 13949, 14001, 14053, 14104, 14155, 14206, 14256, 14305, 14354, 14402,
    14449, 14497, 14543, 14589, 14635, 14680, 14724, 14768, 14811, 14854, 14896, 14937, 14978, 15019, 15059, 15098,
    15137, 15175, 15213, 15250, 15286, 15322, 15357, 15392, 15426, 15460, 15493, 15525, 15557, 15588, 15619, 15649,
    15679, 15707, 15736, 15763, 15791, 15817, 15843, 15868, 15893, 15917, 15941, 15964, 15986, 16008, 16029, 16049,
    16069, 16088, 16107, 16125, 16143, 16160, 16176, 16192, 16207, 16221, 16235, 16248, 16261, 16273, 16284, 16295,
    16305, 16315, 16324, 16332, 16340, 16347, 16353, 16359, 16364, 16369, 16373, 16376, 16379, 16381, 16383, 16384,
    16384,
};
// atan(i / 256) as a binary angle (65536 to the turn), i = 0..256.
constexpr u16 kAtanTab[257] = {
    0, 41, 81, 122, 163, 204, 244, 285, 326, 367, 407, 448, 489, 529, 570, 610,
    651, 692, 732, 773, 813, 854, 894, 935, 975, 1015, 1056, 1096, 1136, 1177, 1217, 1257,
    1297, 1337, 1377, 1417, 1457, 1497, 1537, 1577, 1617, 1656, 1696, 1736, 1775, 1815, 1854, 1894,
    1933, 1973, 2012, 2051, 2090, 2129, 2168, 2207, 2246, 2285, 2324, 2363, 2401, 2440, 2478, 2517,
    2555, 2594, 2632, 2670, 2708, 2746, 2784, 2822, 2860, 2897, 2935, 2973, 3010, 3047, 3085, 3122,
    3159, 3196, 3233, 3270, 3307, 3344, 3380, 3417, 3453, 3490, 3526, 3562, 3599, 3635, 3670, 3706,
    3742, 3778, 3813, 3849, 3884, 3920, 3955, 3990, 4025, 4060, 4095, 4129, 4164, 4199, 4233, 4267,
    4302, 4336, 4370, 4404, 4438, 4471, 4505, 4539, 4572, 4605, 4639, 4672, 4705, 4738, 4771, 4803,
    4836, 4869, 4901, 4933, 4966, 4998, 5030, 5062, 5094, 5125, 5157, 5188, 5220, 5251, 5282, 5313,
    5344, 5375, 5406, 5437, 5467, 5498, 5528, 5559, 5589, 5619, 5649, 5679, 5708, 5738, 5768, 5797,
    5826, 5856, 5885, 5914, 5943, 5972, 6000, 6029, 6058, 6086, 6114, 6142, 6171, 6199, 6227, 6254,
    6282, 6310, 6337, 6365, 6392, 6419, 6446, 6473, 6500, 6527, 6554, 6580, 6607, 6633, 6660, 6686,
    6712, 6738, 6764, 6790, 6815, 6841, 6867, 6892, 6917, 6943, 6968, 6993, 7018, 7043, 7068, 7092,
    7117, 7141, 7166, 7190, 7214, 7238, 7262, 7286, 7310, 7334, 7358, 7381, 7405, 7428, 7451, 7475,
    7498, 7521, 7544, 7566, 7589, 7612, 7635, 7657, 7679, 7702, 7724, 7746, 7768, 7790, 7812, 7834,
    7856, 7877, 7899, 7920, 7942, 7963, 7984, 8005, 8026, 8047, 8068, 8089, 8110, 8131, 8151, 8172,
    8192,
};

} // namespace air_impl

i32 isin_q14(Angle a) {
    using namespace air_impl;
    const u32 q = static_cast<u32>(a) >> 14;        // quadrant
    const u32 r = static_cast<u32>(a) & 0x3FFFu;    // 0..16383 within it
    const u32 i = r >> 6;                           // 0..255
    const u32 f = r & 63u;
    const auto at = [&](u32 k) { return static_cast<i32>(kSinQ14[k]); };
    const i32 up = at(i) + (at(i + 1) - at(i)) * static_cast<i32>(f) / 64;        // rising quarter
    const i32 down = at(256 - i) + (at(255 - i) - at(256 - i)) * static_cast<i32>(f) / 64; // falling quarter
    switch (q) {
    case 0: return up;
    case 1: return down;
    case 2: return -up;
    default: return -down;
    }
}

i32 icos_q14(Angle a) { return isin_q14(static_cast<Angle>(a + 16384)); }

Angle iatan2(i64 dx, i64 dy) {
    using namespace air_impl;
    if (dx == 0 && dy == 0) return 0;
    // The angle from north, clockwise: atan2(dx, dy). Reduce to the first octant.
    const i64 ax = abs_of(dx);
    const i64 ay = abs_of(dy);
    const bool swap = ax > ay;                 // angle from north beyond 45 degrees
    const i64 num = swap ? ay : ax;
    const i64 den = swap ? ax : ay;
    const i64 t = num * 256 * 64 / den;        // tan * 256, with 6 bits of fraction
    const i64 i = t >> 6;
    const i64 f = t & 63;
    i32 o = kAtanTab[i] + (i < 256 ? (static_cast<i32>(kAtanTab[i + 1]) - kAtanTab[i]) * static_cast<i32>(f) / 64 : 0);
    if (swap) o = 16384 - o;                   // in 0..16384: the angle from north in the quadrant
    i32 a;
    if (dx >= 0 && dy >= 0) a = o;
    else if (dx >= 0) a = 32768 - o;
    else if (dy < 0) a = 32768 + o;
    else a = 65536 - o;
    return static_cast<Angle>(a & 0xFFFF);
}

// layout <id> "<name>" year <y> surface grass|paved|jet runway <x0> <y0> <w> <len> noise <side> <end> price <p>
// object <asset> <x> <y> <w> <h> <rot>
// hangar <x> <y>
// grid <w> <h>
// <count> <row>      (h rows in all, south first)
// end
bool load_airports_text(std::string_view text, Content& content, std::string* err) {
    TextScanner sc(text);
    TextLine ln;
    AirportLayout l;
    bool open = false;
    bool in_grid = false;
    i32 gw = 0, gh = 0;
    while (sc.next(ln)) {
        const std::string_view k = ln[0];
        if (!open) {
            if (k != "layout" || ln.size() < 3) return text_error(err, ln.line_no, "expected: layout <id> \"name\" ...");
            l = AirportLayout();
            l.id = std::string(ln[1]);
            l.name = std::string(ln[2]);
            if (content.find_airport(l.id) >= 0) return text_error(err, ln.line_no, "duplicate airport layout id");
            for (std::size_t i = 3; i < ln.size(); ++i) {
                const std::string_view a = ln[i];
                i32 v[4] = {};
                if (a == "year" && i + 1 < ln.size() && parse_i32(ln[i + 1], l.year_from)) {
                    i += 1;
                } else if (a == "surface" && i + 1 < ln.size()) {
                    const std::string_view s = ln[++i];
                    if (s == "grass") l.surface = kAirSurfaceGrass;
                    else if (s == "paved") l.surface = kAirSurfacePaved;
                    else if (s == "jet") l.surface = kAirSurfaceJet;
                    else return text_error(err, ln.line_no, "surface must be grass, paved or jet");
                } else if (a == "runway" && i + 4 < ln.size() && parse_i32(ln[i + 1], v[0]) && parse_i32(ln[i + 2], v[1]) &&
                           parse_i32(ln[i + 3], v[2]) && parse_i32(ln[i + 4], v[3]) && v[0] >= 0 && v[1] >= 0 && v[2] >= 1 && v[3] >= 8 && v[3] < 1000) {
                    l.rw_x0 = static_cast<u8>(v[0]);
                    l.rw_y0 = static_cast<u16>(v[1]);
                    l.rw_w = static_cast<u8>(v[2]);
                    l.rw_len = static_cast<u16>(v[3]);
                    i += 4;
                } else if (a == "noise" && i + 2 < ln.size() && parse_i32(ln[i + 1], v[0]) && parse_i32(ln[i + 2], v[1]) && v[0] >= 0 && v[0] < 256 && v[1] >= 0 && v[1] < 4000) {
                    l.noise_side = static_cast<u8>(v[0]);
                    l.noise_end = static_cast<u16>(v[1]);
                    i += 2;
                } else if (a == "price" && i + 1 < ln.size() && parse_i32(ln[i + 1], l.price) && l.price >= 0) {
                    i += 1;
                } else {
                    return text_error(err, ln.line_no, "bad layout attribute");
                }
            }
            open = true;
            continue;
        }
        if (in_grid) {
            if (k == "end") {
                if (static_cast<i32>(l.grid.size()) != gw * gh) return text_error(err, ln.line_no, "the grid has the wrong number of rows");
                // Derived: stands and holds in reading order; the runway must be all R.
                for (i32 y = 0; y < gh; ++y)
                    for (i32 x = 0; x < gw; ++x) {
                        const u8 t = l.at(x, y);
                        const u32 idx = static_cast<u32>(y * gw + x);
                        if (t == kAirStand) l.stands.push_back(idx);
                        if (t == kAirHold) l.holds.push_back(idx);
                        const bool in_rw = x >= l.rw_x0 && x < l.rw_x0 + l.rw_w && y >= l.rw_y0 && y < l.rw_y0 + l.rw_len;
                        if (in_rw != (t == kAirRunway)) return text_error(err, ln.line_no, "the runway rectangle and the R tiles differ");
                    }
                if (l.stands.empty() || l.holds.size() < 2) return text_error(err, ln.line_no, "a layout needs stands and a hold point at each end");
                if (l.hangar_x >= l.w || l.hangar_y >= l.h) return text_error(err, ln.line_no, "the hangar door is outside the layout");
                const u8 door = l.at(l.hangar_x, l.hangar_y);
                if (door != kAirApron && door != kAirTaxi) return text_error(err, ln.line_no, "the hangar door must be an apron or taxiway tile");
                if (content.airports.size() >= 64) return text_error(err, ln.line_no, "too many airport layouts");
                content.airports.push_back(std::move(l));
                l = AirportLayout();
                open = false;
                in_grid = false;
                continue;
            }
            i32 count = 0;
            if (ln.size() != 2 || !parse_i32(ln[0], count) || count < 1 || static_cast<i32>(ln[1].size()) != gw)
                return text_error(err, ln.line_no, "expected: <count> <row of the grid's width>");
            for (i32 r = 0; r < count; ++r)
                for (const char c : ln[1]) {
                    u8 t = 0;
                    switch (c) {
                    case '.': case 'G': t = kAirGrass; break;
                    case 'R': t = kAirRunway; break;
                    case 'T': t = kAirTaxi; break;
                    case 'H': t = kAirHold; break;
                    case 'A': t = kAirApron; break;
                    case 'S': t = kAirStand; break;
                    case 'B': t = kAirBuilding; break;
                    default: return text_error(err, ln.line_no, "unknown grid character");
                    }
                    l.grid.push_back(t);
                }
            if (static_cast<i32>(l.grid.size()) > gw * gh) return text_error(err, ln.line_no, "the grid has too many rows");
            continue;
        }
        i32 v[5] = {};
        if (k == "object" && ln.size() == 7 && parse_i32(ln[2], v[0]) && parse_i32(ln[3], v[1]) && parse_i32(ln[4], v[2]) && parse_i32(ln[5], v[3]) &&
            parse_i32(ln[6], v[4]) && v[0] >= 0 && v[0] < 256 && v[1] >= 0 && v[1] < 1000 && v[2] >= 1 && v[2] < 64 && v[3] >= 1 && v[3] < 64 && v[4] >= 0 && v[4] < 4) {
            AirportObject o;
            o.asset = std::string(ln[1]);
            o.x = static_cast<u16>(v[0]);
            o.y = static_cast<u16>(v[1]);
            o.w = static_cast<u8>(v[2]);
            o.h = static_cast<u8>(v[3]);
            o.rot = static_cast<u8>(v[4]);
            l.objects.push_back(o);
        } else if (k == "hangar" && ln.size() == 3 && parse_i32(ln[1], v[0]) && parse_i32(ln[2], v[1]) && v[0] >= 0 && v[0] < 256 && v[1] >= 0 && v[1] < 1000) {
            l.hangar_x = static_cast<u16>(v[0]);
            l.hangar_y = static_cast<u16>(v[1]);
        } else if (k == "grid" && ln.size() == 3 && parse_i32(ln[1], gw) && parse_i32(ln[2], gh) && gw >= 4 && gw < 256 && gh >= 8 && gh < 1000) {
            l.w = static_cast<u16>(gw);
            l.h = static_cast<u16>(gh);
            l.grid.reserve(static_cast<std::size_t>(gw * gh));
            in_grid = true;
        } else {
            return text_error(err, ln.line_no, "expected object, hangar or grid");
        }
    }
    if (open) return text_error(err, 0, "a layout is not closed with 'end'");
    return true;
}

int Content::find_airport(std::string_view id) const {
    for (std::size_t i = 0; i < airports.size(); ++i)
        if (airports[i].id == id) return static_cast<int>(i);
    return -1;
}

} // namespace wb
