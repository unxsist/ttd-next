#include "wb/content.h"

#include <algorithm>

#include "wb/serial.h"
#include "wb/text.h"

namespace wb {

int Content::find_object(std::string_view id) const {
    for (std::size_t i = 0; i < objects.size(); ++i)
        if (objects[i].id == id) return static_cast<int>(i);
    return -1;
}

int Content::find_vehicle(std::string_view id) const {
    for (std::size_t i = 0; i < vehicles.size(); ++i)
        if (vehicles[i].id == id) return static_cast<int>(i);
    return -1;
}

int Content::find_cargo(std::string_view id) const {
    for (std::size_t i = 0; i < cargo.size(); ++i)
        if (cargo[i].id == id) return static_cast<int>(i);
    return -1;
}

int Content::find_bridge(std::string_view id) const {
    for (std::size_t i = 0; i < bridges.size(); ++i)
        if (bridges[i].id == id) return static_cast<int>(i);
    return -1;
}

int Content::find_pace(std::string_view id) const {
    for (std::size_t i = 0; i < paces.size(); ++i)
        if (paces[i].id == id) return static_cast<int>(i);
    return -1;
}

int Content::era_at(i32 year) const {
    int at = eras.empty() ? -1 : 0;
    for (std::size_t i = 0; i < eras.size(); ++i)
        if (year >= eras[i].from_year) at = static_cast<int>(i);
    return at;
}

i32 Content::available_from(std::string_view what) const {
    for (const auto& a : available)
        if (a.first == what) return a.second;
    return 0;
}

int Content::find_tier(std::string_view id) const {
    for (std::size_t i = 0; i < tiers.size(); ++i)
        if (tiers[i].id == id) return static_cast<int>(i);
    return -1;
}

int Content::find_industry(std::string_view id) const {
    for (std::size_t i = 0; i < industries.size(); ++i)
        if (industries[i].id == id) return static_cast<int>(i);
    return -1;
}

namespace content_impl {

bool category_from(std::string_view s, ObjCategory& out) {
    if (s == "building") out = ObjCategory::Building;
    else if (s == "nature") out = ObjCategory::Nature;
    else if (s == "prop") out = ObjCategory::Prop;
    else if (s == "life") out = ObjCategory::Life;
    else if (s == "structure") out = ObjCategory::Structure;
    else return false;
    return true;
}

// The duties a vehicle may have (docs/design/fleet.md 6.3).
bool duty_ok(std::string_view s) {
    for (const char* d : {"express", "local", "suburban", "mixed", "freight", "trip", "high_speed", "maglev", "coach", "wagon", "tender",
                          "town_bus", "coach_road", "lorry", "mail", "passenger", "freight_water", "airliner"})
        if (s == d) return true;
    return false;
}

bool role_from(std::string_view s, VehicleRole& out) {
    if (s == "loco") out = VehicleRole::Loco;
    else if (s == "tender") out = VehicleRole::Tender;
    else if (s == "coach") out = VehicleRole::Coach;
    else if (s == "wagon") out = VehicleRole::Wagon;
    else if (s == "brake") out = VehicleRole::Brake;
    else return false;
    return true;
}

bool vehicle_ok(const VehicleType& v, std::string& why) {
    if (v.is_aircraft()) { // no rail figures: its length (up to 100 m) and its cruise speed
        if (v.length_mm < 2000 || v.length_mm > 100000) why = "length out of range";
        else if (v.max_speed_mm_s <= v.air.approach_mm_s) why = "an aircraft's max_speed (cruise) must exceed its approach speed";
        else return true;
        return false;
    }
    if (v.waters != 0) { // a ship: one hull, no guide points or wheels
        if (v.length_mm < 5000 || v.length_mm > 250000) why = "a ship's length must be 5 to 250 m";
        else if (v.beam_mm < 1000 || v.beam_mm > 60000) why = "a ship needs its beam, 1 to 60 m";
        else if (v.max_speed_mm_s <= 0) why = "a ship needs its max_speed";
        else return true;
        return false;
    }
    if (v.length_mm < 2000 || v.length_mm > 40000) why = "length out of range";
    else if (v.mass_kg <= 0) why = "mass missing";
    else if (v.guide_front_mm < 0 || v.guide_rear_mm <= v.guide_front_mm || v.guide_rear_mm > v.length_mm)
        why = "guide points must satisfy 0 <= front < rear <= length";
    else if (v.brake_mm_s2 <= 0) why = "brake missing";
    else return true;
    return false;
}

} // namespace content_impl

bool load_objects_text(std::string_view text, Content& content, std::string* err) {
    TextScanner sc(text);
    TextLine ln;
    while (sc.next(ln)) {
        if (!ln.is("object")) return text_error(err, ln.line_no, "expected 'object'");
        if (ln.size() < 3) return text_error(err, ln.line_no, "object needs an id and a category");
        ObjectType t;
        t.id = std::string(ln[1]);
        t.asset = t.id;
        if (content.find_object(t.id) >= 0) return text_error(err, ln.line_no, "duplicate object id");
        if (!content_impl::category_from(ln[2], t.category))
            return text_error(err, ln.line_no, "unknown object category");
        for (std::size_t i = 3; i < ln.size(); ++i) {
            const std::string_view k = ln[i];
            i32 a = 0;
            i32 b = 0;
            if (k == "footprint") {
                if (!parse_i32(ln[i + 1], a) || !parse_i32(ln[i + 2], b) || a < 1 || b < 1 || a > 16 || b > 16)
                    return text_error(err, ln.line_no, "footprint needs two sizes from 1 to 16");
                t.fp_w = static_cast<u8>(a);
                t.fp_h = static_cast<u8>(b);
                t.flags = static_cast<u8>(t.flags | kObjBlocks);
                i += 2;
            } else if (k == "height") {
                if (!parse_i32(ln[i + 1], a) || a < 0 || a > 200)
                    return text_error(err, ln.line_no, "height needs metres from 0 to 200");
                t.height_m = static_cast<u8>(a);
                i += 1;
            } else if (k == "radius") {
                if (!parse_i32(ln[i + 1], a) || a < 0 || a > 255)
                    return text_error(err, ln.line_no, "radius needs decimetres from 0 to 255");
                t.radius_dm = static_cast<u8>(a);
                i += 1;
            } else if (k == "asset") {
                if (ln[i + 1].empty()) return text_error(err, ln.line_no, "asset needs an id");
                t.asset = std::string(ln[i + 1]);
                i += 1;
            } else if (k == "population") {
                if (!parse_i32(ln[i + 1], a) || a < 0 || a > 60000) return text_error(err, ln.line_no, "population needs a number of people");
                t.population = static_cast<u16>(a);
                i += 1;
            } else if (k == "accept") {
                // accept <passenger points> <mail points>
                if (!parse_i32(ln[i + 1], a) || !parse_i32(ln[i + 2], b) || a < 0 || b < 0 || a > 255 || b > 255)
                    return text_error(err, ln.line_no, "accept needs passenger and mail points, 0 to 255");
                t.accept_passengers = static_cast<u8>(a);
                t.accept_mail = static_cast<u8>(b);
                i += 2;
            } else if (k == "class") {
                if (!parse_i32(ln[i + 1], a) || a < 1 || a > 6) return text_error(err, ln.line_no, "class needs a height class, 1 to 6");
                t.height_class = static_cast<u8>(a);
                i += 1;
            } else if (k == "plot") {
                const std::string_view p = ln[i + 1];
                if (p == "housing") t.plot = 0;
                else if (p == "centre") t.plot = 1;
                else if (p == "industry") t.plot = 2;
                else if (p == "station_quarter") t.plot = 3;
                else return text_error(err, ln.line_no, "plot must be housing, centre, industry or station_quarter");
                i += 1;
            } else if (k == "years") {
                if (!parse_i32(ln[i + 1], a) || !parse_i32(ln[i + 2], b) || (b != 0 && b < a)) return text_error(err, ln.line_no, "years needs: <first> <last, 0 = still built>");
                t.year_from = static_cast<i16>(a);
                t.year_to = static_cast<i16>(b);
                i += 2;
            } else if (k == "keep") {
                t.keep = true;
            } else if (k == "main_road") {
                t.main_road = true;
            } else if (k == "site") {
                const std::string_view v = ln[i + 1];
                t.site = v == "square" ? kSiteSquare : v == "corner" ? kSiteCorner : v == "water" ? kSiteWater : v == "green" ? kSiteGreen : v == "edge" ? kSiteEdge : 255;
                if (t.site == 255) return text_error(err, ln.line_no, "site needs square, corner, water, green or edge");
                i += 1;
            } else if (k == "weight") {
                if (!parse_i32(ln[i + 1], a) || a < 0 || a > 10000) return text_error(err, ln.line_no, "weight needs a number, 0 to 10000 (100 is usual)");
                t.weight = static_cast<u16>(a);
                i += 1;
            } else if (k == "per") {
                if (!parse_i32(ln[i + 1], a) || a < 1 || a > 65535) return text_error(err, ln.line_no, "per needs people, 1 to 65535");
                t.per_people = static_cast<u16>(a);
                i += 1;
            } else if (k == "accepts") {
                // accepts <cargo id> <points>: one more cargo it takes in
                const int cargo = content.find_cargo(ln[i + 1]);
                if (cargo < 0 || !parse_i32(ln[i + 2], a) || a < 0 || a > 255) return text_error(err, ln.line_no, "accepts needs a known cargo id and points, 0 to 255");
                if (t.accept_cargo < 0) {
                    t.accept_cargo = static_cast<i16>(cargo);
                    t.accept_cargo_points = static_cast<u8>(a);
                }
                t.accepts.push_back({static_cast<i16>(cargo), static_cast<u8>(a)});
                i += 2;
            } else if (k == "edge") {
                t.flags = static_cast<u8>(t.flags | kObjEdge);
            } else if (k == "edge_y") {
                t.flags = static_cast<u8>(t.flags | kObjEdge | kObjEdgeAssetY);
            } else if (k == "water") {
                t.flags = static_cast<u8>(t.flags | kObjOnWater);
            } else {
                return text_error(err, ln.line_no, "unknown object attribute");
            }
        }
        if (content.objects.size() >= 65535) return text_error(err, ln.line_no, "too many object types");
        content.objects.push_back(std::move(t));
    }
    return true;
}

bool load_vehicles_text(std::string_view text, Content& content, std::string* err) {
    TextScanner sc(text);
    TextLine ln;
    bool open = false;
    VehicleType v;
    while (sc.next(ln)) {
        const std::string_view k = ln[0];
        if (!open) {
            if (k != "vehicle" || ln.size() != 2) return text_error(err, ln.line_no, "expected 'vehicle <id>'");
            v = VehicleType();
            v.id = std::string(ln[1]);
            v.asset = v.id;
            v.name = v.id;
            if (content.find_vehicle(v.id) >= 0) return text_error(err, ln.line_no, "duplicate vehicle id");
            open = true;
            continue;
        }
        if (k == "end") {
            std::string why;
            if (!content_impl::vehicle_ok(v, why)) return text_error(err, ln.line_no, why);
            if (content.vehicles.size() >= 65535) return text_error(err, ln.line_no, "too many vehicle types");
            content.vehicles.push_back(v);
            open = false;
        } else if (k == "name") {
            v.name = std::string(ln[1]);
        } else if (k == "duty") {
            if (!content_impl::duty_ok(ln[1])) return text_error(err, ln.line_no, "unknown duty");
            v.duty = std::string(ln[1]);
        } else if (k == "maker") {
            v.maker = std::string(ln[1]);
        } else if (k == "successor") {
            v.successor = std::string(ln[1]);
        } else if (k == "tender") {
            v.tender = std::string(ln[1]);
        } else if (k == "asset") {
            v.asset = std::string(ln[1]);
        } else if (k == "role") {
            if (!content_impl::role_from(ln[1], v.role)) return text_error(err, ln.line_no, "unknown role");
        } else if (k == "capacity") {
            // capacity <cargo id> <units>
            const int cargo = content.find_cargo(ln[1]);
            if (cargo < 0 || !parse_i32(ln[2], v.capacity) || v.capacity < 0 || v.capacity > 60000)
                return text_error(err, ln.line_no, "capacity needs a known cargo id (load cargo first) and units");
            v.cargo = static_cast<i16>(cargo);
        } else if (k == "cab") {
            if (ln[1] == "none") v.cab = 0;
            else if (ln[1] == "front") v.cab = 1;
            else if (ln[1] == "both") v.cab = 2;
            else return text_error(err, ln.line_no, "cab must be none, front or both");
        } else if (k == "stays_with_engine") {
            v.stays_with_engine = true;
        } else if (k == "years") {
            if (!parse_i32(ln[1], v.year_from) || !parse_i32(ln[2], v.year_to) || (v.year_to != 0 && v.year_to < v.year_from))
                return text_error(err, ln.line_no, "years needs: <first year on sale> <last year, 0 = still on sale>");
        } else if (k == "life") {
            if (!parse_i32(ln[1], v.life_years) || v.life_years < 1 || v.life_years > 200) return text_error(err, ln.line_no, "life needs years, 1 to 200");
        } else if (k == "capacity2") { // a second hold: capacity2 <cargo> <units> (an aircraft's mail)
            const int ci = ln.size() == 3 ? content.find_cargo(ln[1]) : -1;
            if (ci < 0 || !parse_i32(ln[2], v.capacity2) || v.capacity2 < 0) return text_error(err, ln.line_no, "capacity2 needs a known cargo id and units");
            v.cargo2 = static_cast<i16>(ci);
        } else if (k == "air") { // air approach <mm/s> cruise_level <m> runway grass|paved <tiles> fee <money> [climb <permille>] [sink <permille>] [turn <angle a tick>]
            for (std::size_t i = 1; i + 1 < ln.size(); i += 2) {
                const std::string_view a = ln[i];
                i32 n = 0;
                if (a == "runway" && i + 2 < ln.size()) {
                    if (ln[i + 1] == "grass") v.air.runway_surface = 0;
                    else if (ln[i + 1] == "paved") v.air.runway_surface = 1;
                    else return text_error(err, ln.line_no, "runway needs grass or paved and tiles");
                    if (!parse_i32(ln[i + 2], n) || n < 8 || n > 1000) return text_error(err, ln.line_no, "runway needs tiles, 8 to 1000");
                    v.air.runway_tiles = static_cast<u16>(n);
                    ++i;
                    continue;
                }
                if (!parse_i32(ln[i + 1], n) || n < 0) return text_error(err, ln.line_no, "bad air attribute");
                if (a == "approach") v.air.approach_mm_s = n;
                else if (a == "cruise_level") v.air.cruise_level_m = n;
                else if (a == "fee") v.air.landing_fee = n;
                else if (a == "climb") v.air.climb_permille = n;
                else if (a == "sink") v.air.sink_permille = n;
                else if (a == "turn") v.air.turn_rate = n;
                else return text_error(err, ln.line_no, "unknown air attribute");
            }
            if (v.air.runway_tiles == 0 || v.air.approach_mm_s <= 0 || v.air.cruise_level_m <= 0) return text_error(err, ln.line_no, "air needs approach, cruise_level and runway");
        } else if (k == "fare") {
            if (!parse_i32(ln[1], v.fare_permille) || v.fare_permille < 100 || v.fare_permille > 10000) return text_error(err, ln.line_no, "fare needs per mille, 100 to 10000");
        } else if (k == "waters") {
            const std::string_view t = ln[1];
            if (t == "canal") v.waters = 1;
            else if (t == "river") v.waters = 2;
            else if (t == "sea") v.waters = 3;
            else return text_error(err, ln.line_no, "waters must be canal, river or sea");
        } else if (k == "reliability") {
            if (!parse_i32(ln[1], v.reliability) || v.reliability < 100 || v.reliability > 1000) return text_error(err, ln.line_no, "reliability needs per mille, 100 to 1000");
        } else if (k == "traction") {
            const std::string_view t = ln[1];
            if (t == "steam") v.traction = kTractionSteam;
            else if (t == "diesel") v.traction = kTractionDiesel;
            else if (t == "electric") v.traction = kTractionElectric;
            else if (t == "maglev") v.traction = kTractionMaglev;
            else return text_error(err, ln.line_no, "traction must be steam, diesel, electric or maglev");
        } else if (k == "needs") {
            const std::string_view t = ln[1];
            if (t == "electric") v.needs = 1;
            else if (t == "highspeed") v.needs = 2;
            else if (t == "maglev") v.needs = 3;
            else return text_error(err, ln.line_no, "needs must be electric, highspeed or maglev");
        } else if (k == "mode") {
            const std::string_view t = ln[1];
            if (t == "rail") v.mode = kModeRail;
            else if (t == "road") v.mode = kModeRoad;
            else if (t == "water") v.mode = kModeWater;
            else if (t == "air") v.mode = kModeAir;
            else return text_error(err, ln.line_no, "mode must be rail, road, water or air");
        } else if (k == "trailer") {
            // trailer <asset id> <length mm> <kingpin from the vehicle front, mm>
            v.trailer_asset = std::string(ln[1]);
            if (!parse_i32(ln[2], v.trailer_length_mm) || !parse_i32(ln[3], v.trailer_hitch_mm) || v.trailer_length_mm <= 0 || v.trailer_hitch_mm <= 0)
                return text_error(err, ln.line_no, "trailer needs: <asset> <length mm> <kingpin from front mm>");
        } else if (k == "guide") {
            if (!parse_i32(ln[1], v.guide_front_mm) || !parse_i32(ln[2], v.guide_rear_mm))
                return text_error(err, ln.line_no, "guide needs two positions");
        } else if (k == "bogie") {
            BogieDef b;
            if (!parse_i32(ln[1], b.pivot_mm) || !parse_i32(ln[2], b.wheel_radius_mm) || ln.size() < 4)
                return text_error(err, ln.line_no, "bogie needs: pivot radius axle-offsets...");
            for (std::size_t i = 3; i < ln.size(); ++i) {
                i32 off = 0;
                if (!parse_i32(ln[i], off)) return text_error(err, ln.line_no, "bad axle offset");
                b.axle_offsets_mm.push_back(off);
            }
            v.bogies.push_back(std::move(b));
        } else if (k == "axle") {
            AxleDef a;
            if (!parse_i32(ln[1], a.pos_mm) || !parse_i32(ln[2], a.wheel_radius_mm))
                return text_error(err, ln.line_no, "axle needs: position radius [driver]");
            a.driver = ln[3] == "driver";
            v.axles.push_back(a);
        } else {
            i32* field = nullptr;
            if (k == "length") field = &v.length_mm;
            else if (k == "mass") field = &v.mass_kg;
            else if (k == "power") field = &v.power_w;
            else if (k == "tractive") field = &v.tractive_n;
            else if (k == "max_speed") field = &v.max_speed_mm_s;
            else if (k == "brake") field = &v.brake_mm_s2;
            else if (k == "price") field = &v.price;
            else if (k == "running_cost") field = &v.running_cost;
            else if (k == "beam") field = &v.beam_mm;
            if (field == nullptr) return text_error(err, ln.line_no, "unknown vehicle attribute");
            if (!parse_i32(ln[1], *field) || *field < 0) return text_error(err, ln.line_no, "bad number");
        }
    }
    if (open) return text_error(err, sc.line_no(), "vehicle block not closed with 'end'");
    // A successor or a tender must be a vehicle of the roster (a tender one that stays with its engine).
    for (const VehicleType& vt : content.vehicles) {
        if (!vt.successor.empty() && (content.find_vehicle(vt.successor) < 0 || vt.successor == vt.id))
            return text_error(err, sc.line_no(), "vehicle " + vt.id + ": successor " + vt.successor + " is not another vehicle of the roster");
        if (!vt.tender.empty()) {
            const int t = content.find_vehicle(vt.tender);
            if (t < 0 || content.vehicles[static_cast<std::size_t>(t)].role != VehicleRole::Tender)
                return text_error(err, sc.line_no(), "vehicle " + vt.id + ": tender " + vt.tender + " is not a tender of the roster");
        }
    }
    return true;
}

bool load_cargo_text(std::string_view text, Content& content, std::string* err) {
    // cargo <id> "<name>" <unit> rate <m per unit-km> base <m> fast <ticks> slow <ticks> floor <permille>
    //       mass <kg> handling <units> patience <ticks>
    TextScanner sc(text);
    TextLine ln;
    while (sc.next(ln)) {
        if (!ln.is("cargo") || ln.size() < 4) return text_error(err, ln.line_no, "expected: cargo <id> \"name\" <unit> ...");
        CargoType c;
        c.id = std::string(ln[1]);
        c.name = std::string(ln[2]);
        c.unit = std::string(ln[3]);
        if (content.find_cargo(c.id) >= 0) return text_error(err, ln.line_no, "duplicate cargo id");
        for (std::size_t i = 4; i + 1 < ln.size(); i += 2) {
            i32* field = nullptr;
            const std::string_view k = ln[i];
            if (k == "rate") field = &c.rate_milli;
            else if (k == "base") field = &c.base_m;
            else if (k == "fast") field = &c.fast_ticks;
            else if (k == "slow") field = &c.slow_ticks;
            else if (k == "floor") field = &c.floor_permille;
            else if (k == "mass") field = &c.mass_kg;
            else if (k == "handling") field = &c.handling;
            else if (k == "patience") field = &c.patience_ticks;
            else if (k == "class") {
                const std::string_view v = ln[i + 1];
                if (v == "passengers") c.cls = kCargoPassengers;
                else if (v == "mail") c.cls = kCargoMail;
                else if (v == "bulk") c.cls = kCargoBulk;
                else if (v == "piece") c.cls = kCargoPiece;
                else if (v == "liquid") c.cls = kCargoLiquid;
                else if (v == "timber") c.cls = kCargoTimber;
                else return text_error(err, ln.line_no, "cargo class must be passengers, mail, bulk, piece, liquid or timber");
                continue;
            }
            if (field == nullptr || !parse_i32(ln[i + 1], *field) || *field < 0) return text_error(err, ln.line_no, "bad cargo attribute");
        }
        if (c.handling < 1 || c.slow_ticks < 1 || c.patience_ticks < 1) return text_error(err, ln.line_no, "cargo needs handling, slow and patience above zero");
        if (content.cargo.size() >= static_cast<std::size_t>(kMaxCargo)) return text_error(err, ln.line_no, "too many cargo types");
        content.cargo.push_back(std::move(c));
    }
    return true;
}

bool load_bridges_text(std::string_view text, Content& content, std::string* err) {
    // bridge <id> "<name>" tile <price> level <price> max_height <levels> top_speed <mm/s> abutment <mm>
    TextScanner sc(text);
    TextLine ln;
    while (sc.next(ln)) {
        if (!ln.is("bridge") || ln.size() < 3) return text_error(err, ln.line_no, "expected: bridge <id> \"name\" ...");
        BridgeKind b;
        b.id = std::string(ln[1]);
        b.name = std::string(ln[2]);
        if (content.find_bridge(b.id) >= 0) return text_error(err, ln.line_no, "duplicate bridge id");
        for (std::size_t i = 3; i + 1 < ln.size(); i += 2) {
            i32* field = nullptr;
            const std::string_view k = ln[i];
            if (k == "tile") field = &b.price_tile;
            else if (k == "level") field = &b.price_level;
            else if (k == "max_height") field = &b.max_height;
            else if (k == "top_speed") field = &b.top_speed_mm_s;
            else if (k == "abutment") field = &b.abutment_mm;
            if (field == nullptr || !parse_i32(ln[i + 1], *field) || *field < 0) return text_error(err, ln.line_no, "bad bridge attribute");
        }
        if (b.max_height < 1) return text_error(err, ln.line_no, "bridge needs max_height");
        if (content.bridges.size() >= 250) return text_error(err, ln.line_no, "too many bridge kinds");
        content.bridges.push_back(std::move(b));
    }
    return true;
}

bool load_eras_text(std::string_view text, Content& content, std::string* err) {
    // era <id> "<name>" from <year>  |  pace <id> "<name>" <ticks per year> [default]  |  available <what> <year>
    TextScanner sc(text);
    TextLine ln;
    while (sc.next(ln)) {
        if (ln.is("era")) {
            EraDef e;
            e.id = std::string(ln[1]);
            e.name = std::string(ln[2]);
            if (ln[3] != "from" || !parse_i32(ln[4], e.from_year)) return text_error(err, ln.line_no, "era needs: <id> \"name\" from <year>");
            if (!content.eras.empty() && e.from_year <= content.eras.back().from_year) return text_error(err, ln.line_no, "eras must be in order of their years");
            content.eras.push_back(std::move(e));
        } else if (ln.is("pace")) {
            PaceDef pc;
            pc.id = std::string(ln[1]);
            pc.name = std::string(ln[2]);
            if (!parse_i32(ln[3], pc.ticks_per_year) || pc.ticks_per_year < 300) return text_error(err, ln.line_no, "pace needs: <id> \"name\" <ticks per year, 300 or more>");
            if (ln[4] == "default") content.default_pace = static_cast<i16>(content.paces.size());
            content.paces.push_back(std::move(pc));
        } else if (ln.is("available")) {
            i32 year = 0;
            if (ln[1].empty() || !parse_i32(ln[2], year)) return text_error(err, ln.line_no, "available needs: <what> <year>");
            content.available.emplace_back(std::string(ln[1]), year);
        } else {
            return text_error(err, ln.line_no, "expected era, pace or available");
        }
    }
    return true;
}

bool load_tiers_text(std::string_view text, Content& content, std::string* err) {
    // tier <id> "<name>" [start_money <n>] [build <permille>] [running <permille>] [upkeep <permille>]
    //      [income <permille>] [rating_start <n>] [rating_floor <n>] [natural <permille>] [default]
    TextScanner sc(text);
    TextLine ln;
    while (sc.next(ln)) {
        if (!ln.is("tier") || ln.size() < 3) return text_error(err, ln.line_no, "expected: tier <id> \"name\" ...");
        TierRules t;
        t.id = std::string(ln[1]);
        t.name = std::string(ln[2]);
        if (content.find_tier(t.id) >= 0) return text_error(err, ln.line_no, "duplicate tier id");
        bool is_default = false;
        for (std::size_t i = 3; i < ln.size(); ++i) {
            const std::string_view k = ln[i];
            if (k == "default") {
                is_default = true;
                continue;
            }
            if (k == "auto_resolve") {
                t.auto_resolve = true;
                continue;
            }
            if (k == "industry_close_last") {
                t.ind_keep_last = false;
                continue;
            }
            if (k == "industry_decline") { // industry_decline <unserved> <dropped> (per mille of base a month)
                i64 a = 0, b = 0;
                if (!parse_i64(ln[i + 1], a) || !parse_i64(ln[i + 2], b) || a < 0 || b < 0 || a > 1000 || b > 1000) return text_error(err, ln.line_no, "industry_decline needs two per-mille values");
                t.ind_decline_unserved = static_cast<i32>(a);
                t.ind_decline_dropped = static_cast<i32>(b);
                i += 2;
                continue;
            }
            if (k == "breakdowns") {
                const std::string_view b = ln[i + 1];
                ++i;
                if (b == "off") t.breakdowns = 0;
                else if (b == "mild") t.breakdowns = 1;
                else if (b == "on") t.breakdowns = 2;
                else return text_error(err, ln.line_no, "breakdowns must be off, mild or on");
                continue;
            }
            i64 v = 0;
            if (!parse_i64(ln[i + 1], v) || v < 0 || v > 1000000000) return text_error(err, ln.line_no, "bad tier value");
            ++i;
            if (k == "start_money") t.start_money = v;
            else if (k == "build") t.build_permille = static_cast<i32>(v);
            else if (k == "running") t.running_permille = static_cast<i32>(v);
            else if (k == "upkeep") t.upkeep_permille = static_cast<i32>(v);
            else if (k == "income") t.income_permille = static_cast<i32>(v);
            else if (k == "rating_start") t.rating_start = static_cast<i32>(v);
            else if (k == "rating_floor") t.rating_floor = static_cast<i32>(v);
            else if (k == "natural") t.natural_service = static_cast<i32>(v);
            else if (k == "recall_fee") t.recall_fee_permille = static_cast<i32>(v);
            else if (k == "industry_warn") t.ind_warn_years = static_cast<i32>(v); // economy years failing before notice (0 never)
            else return text_error(err, ln.line_no, "unknown tier attribute");
        }
        if (content.tiers.size() >= 16) return text_error(err, ln.line_no, "too many tiers");
        if (is_default) content.default_tier = static_cast<i16>(content.tiers.size());
        content.tiers.push_back(std::move(t));
    }
    if (content.default_tier < 0 && !content.tiers.empty()) content.default_tier = 0;
    return true;
}

bool load_industries_text(std::string_view text, Content& content, std::string* err) {
    // industry <id> "<name>" primary|processing|consumer footprint <w> <h> [produce <cargo> <units>]...
    //          [input <cargo> <units>]... [output <cargo> <units>]... [capacity <runs>] [accept <cargo>]... [asset <id>]
    TextScanner sc(text);
    TextLine ln;
    while (sc.next(ln)) {
        if (!ln.is("industry") || ln.size() < 4) return text_error(err, ln.line_no, "expected: industry <id> \"name\" primary|processing|consumer ...");
        IndustryType t;
        t.id = std::string(ln[1]);
        t.name = std::string(ln[2]);
        t.asset = "industry_" + t.id;
        if (content.find_industry(t.id) >= 0) return text_error(err, ln.line_no, "duplicate industry id");
        const std::string_view kind = ln[3];
        if (kind == "primary") t.kind = IndustryKind::Primary;
        else if (kind == "processing") t.kind = IndustryKind::Processing;
        else if (kind == "consumer") t.kind = IndustryKind::Consumer;
        else return text_error(err, ln.line_no, "industry kind must be primary, processing or consumer");
        for (std::size_t i = 4; i < ln.size(); ++i) {
            const std::string_view k = ln[i];
            i32 a = 0;
            i32 b = 0;
            if (k == "footprint") {
                if (!parse_i32(ln[i + 1], a) || !parse_i32(ln[i + 2], b) || a < 1 || b < 1 || a > 8 || b > 8) return text_error(err, ln.line_no, "footprint needs two sizes from 1 to 8");
                t.fp_w = static_cast<u8>(a);
                t.fp_h = static_cast<u8>(b);
                i += 2;
            } else if (k == "produce" || k == "input" || k == "output") {
                const int cargo = content.find_cargo(ln[i + 1]);
                if (cargo < 0 || !parse_i32(ln[i + 2], a) || a < 1 || a > 100000) return text_error(err, ln.line_no, "needs a known cargo id and a number of units");
                CargoAmount ca;
                ca.cargo = static_cast<i16>(cargo);
                ca.amount = a;
                (k == "produce" ? t.produce : (k == "input" ? t.inputs : t.outputs)).push_back(ca);
                i += 2;
            } else if (k == "capacity") {
                if (!parse_i32(ln[i + 1], a) || a < 1 || a > 100000) return text_error(err, ln.line_no, "capacity needs runs per month");
                t.capacity = a;
                i += 1;
            } else if (k == "accept") {
                const int cargo = content.find_cargo(ln[i + 1]);
                if (cargo < 0) return text_error(err, ln.line_no, "accept needs a known cargo id");
                t.accepts.push_back(static_cast<i16>(cargo));
                i += 1;
            } else if (k == "asset") {
                if (ln[i + 1].empty()) return text_error(err, ln.line_no, "asset needs an id");
                if (i + 3 < ln.size() && ln[i + 2] == "from") { // asset <id> from <year>: a later look
                    if (!parse_i32(ln[i + 3], a) || a < 1800 || a > 2200) return text_error(err, ln.line_no, "asset ... from needs a year");
                    t.assets.push_back({a, std::string(ln[i + 1])});
                    i += 3;
                } else {
                    t.asset = std::string(ln[i + 1]);
                    i += 1;
                }
            } else if (k == "years") {
                if (!parse_i32(ln[i + 1], a) || !parse_i32(ln[i + 2], b) || a < 0 || b < 0) return text_error(err, ln.line_no, "years needs two years (0: open)");
                t.year_from = static_cast<i16>(a);
                t.year_to = static_cast<i16>(b);
                i += 2;
            } else if (k == "era") { // era <year> <permille> [<year> <permille>]...
                std::size_t j = i + 1;
                while (j + 1 < ln.size() && parse_i32(ln[j], a) && a >= 1800 && a <= 2200 && parse_i32(ln[j + 1], b) && b >= 0 && b <= 10000) {
                    if (!t.era.empty() && t.era.back().first >= a) return text_error(err, ln.line_no, "era years must rise");
                    t.era.push_back({a, b});
                    j += 2;
                }
                if (t.era.empty()) return text_error(err, ln.line_no, "era needs year and per-mille pairs");
                i = j - 1;
            } else if (k == "density" || k == "apart" || k == "near_water" || k == "woods") {
                if (!parse_i32(ln[i + 1], a) || a < 0) return text_error(err, ln.line_no, "needs a number");
                (k == "density" ? t.density : (k == "apart" ? t.apart : (k == "near_water" ? t.near_water : t.woods))) = a;
                i += 1;
            } else if (k == "supply") { // supply <min> <max>: a maker of each input this far off
                if (!parse_i32(ln[i + 1], a) || !parse_i32(ln[i + 2], b) || a < 0 || b < a) return text_error(err, ln.line_no, "supply needs a least and a most");
                t.supply_min = a;
                t.supply_max = b;
                i += 2;
            } else if (k == "town_dist") {
                if (!parse_i32(ln[i + 1], a) || !parse_i32(ln[i + 2], b) || a < 0 || b < a) return text_error(err, ln.line_no, "town_dist needs a least and a most");
                t.town_min = a;
                t.town_max = b;
                i += 2;
            } else if (k == "hills") {
                t.hills = true;
            } else {
                return text_error(err, ln.line_no, "unknown industry attribute");
            }
        }
        if (t.kind == IndustryKind::Primary && t.produce.empty()) return text_error(err, ln.line_no, "a primary industry produces something");
        if (t.kind == IndustryKind::Processing && (t.inputs.empty() || t.outputs.empty() || t.capacity == 0))
            return text_error(err, ln.line_no, "a processing industry needs inputs, outputs and a capacity");
        if (t.kind == IndustryKind::Consumer && t.accepts.empty()) return text_error(err, ln.line_no, "a consumer accepts something");
        if (t.kind == IndustryKind::Processing)
            for (const CargoAmount& in : t.inputs) t.accepts.push_back(in.cargo);
        if (content.industries.size() >= 250) return text_error(err, ln.line_no, "too many industry types");
        std::sort(t.assets.begin(), t.assets.end());
        content.industries.push_back(std::move(t));
    }
    return true;
}

i32 industry_era_permille(const IndustryType& t, i32 year) {
    if (t.era.empty()) return 1000;
    if (year <= t.era.front().first) return t.era.front().second;
    for (std::size_t k = 1; k < t.era.size(); ++k) {
        const auto& a = t.era[k - 1];
        const auto& b = t.era[k];
        if (year <= b.first) return a.second + (b.second - a.second) * (year - a.first) / (b.first - a.first);
    }
    return t.era.back().second;
}

const std::string& industry_asset(const IndustryType& t, i32 year) {
    const std::string* best = &t.asset;
    for (const auto& a : t.assets)
        if (year >= a.first) best = &a.second;
    return *best;
}

void finish_content(Content& content) {
    content.passengers = static_cast<i16>(content.find_cargo("passengers"));
    content.mail = static_cast<i16>(content.find_cargo("mail"));
    Hasher64 h(0x57425F434F4E54ull);
    Writer w(&h);
    w.put_u32(static_cast<u32>(content.objects.size()));
    for (const ObjectType& t : content.objects) {
        w.put_str(t.id);
        w.put_u8(static_cast<u8>(t.category));
        w.put_u8(t.fp_w);
        w.put_u8(t.fp_h);
        w.put_u8(t.flags);
        w.put_u8(t.height_m);
        w.put_u8(t.radius_dm);
        w.put_u16(t.population);
        w.put_u8(t.accept_passengers);
        w.put_u8(t.accept_mail);
        if (t.accept_cargo >= 0) { // (absent from the hash when unused, so older content keeps its hash)
            w.put_i16(t.accept_cargo);
            w.put_u8(t.accept_cargo_points);
            if (t.accepts.size() > 1)
                for (std::size_t k = 1; k < t.accepts.size(); ++k) {
                    w.put_i16(t.accepts[k].first);
                    w.put_u8(t.accepts[k].second);
                }
        }
        if (t.height_class != 0 || t.keep) {
            w.put_u8(t.height_class);
            w.put_u8(t.plot);
            w.put_i16(t.year_from);
            w.put_i16(t.year_to);
            w.put_bool(t.keep);
        }
        if (t.main_road || t.per_people != 0) { // (absent when unused: older content keeps its hash)
            w.put_bool(t.main_road);
            w.put_u16(t.per_people);
        }
        if (t.weight != 100) w.put_u16(t.weight); // (absent at the usual weight: older content keeps its hash)
        if (t.site != 0) w.put_u8(t.site);
    }
    w.put_u32(static_cast<u32>(content.vehicles.size()));
    for (const VehicleType& v : content.vehicles) {
        w.put_str(v.id);
        w.put_u8(static_cast<u8>(v.role));
        w.put_i32(v.length_mm);
        w.put_i32(v.mass_kg);
        w.put_i32(v.power_w);
        w.put_i32(v.tractive_n);
        w.put_i32(v.max_speed_mm_s);
        w.put_i32(v.brake_mm_s2);
        w.put_i32(v.guide_front_mm);
        w.put_i32(v.guide_rear_mm);
        w.put_u32(static_cast<u32>(v.bogies.size()));
        for (const BogieDef& b : v.bogies) {
            w.put_i32(b.pivot_mm);
            w.put_i32(b.wheel_radius_mm);
            w.put_u32(static_cast<u32>(b.axle_offsets_mm.size()));
            for (const i32 off : b.axle_offsets_mm) w.put_i32(off);
        }
        w.put_u32(static_cast<u32>(v.axles.size()));
        for (const AxleDef& a : v.axles) {
            w.put_i32(a.pos_mm);
            w.put_i32(a.wheel_radius_mm);
            w.put_bool(a.driver);
        }
        w.put_i32(v.price);
        w.put_i32(v.running_cost);
        w.put_i16(v.cargo);
        w.put_i32(v.capacity);
        w.put_u8(v.cab);
        w.put_bool(v.stays_with_engine);
        if (v.year_from != 0 || v.year_to != 0 || v.life_years != 30 || v.reliability != 900 || v.traction != 0 || v.needs != 0) { // (older rosters keep their hash)
            for (const i32 f : {v.year_from, v.year_to, v.life_years, v.reliability}) w.put_i32(f);
            w.put_u8(v.traction);
            w.put_u8(v.needs);
        }
        if (v.fare_permille != 1000) w.put_i32(v.fare_permille);
        if (v.mode != kModeRail || !v.trailer_asset.empty()) { // (older rosters keep their hash)
            w.put_u8(v.mode);
            w.put_str(v.trailer_asset);
            w.put_i32(v.trailer_length_mm);
            w.put_i32(v.trailer_hitch_mm);
        }
        if (v.is_aircraft() || v.cargo2 >= 0) { // (rosters without aircraft keep their hash)
            w.put_i16(v.cargo2);
            w.put_i32(v.capacity2);
            for (const i32 f : {v.air.approach_mm_s, v.air.cruise_level_m, v.air.landing_fee, v.air.climb_permille, v.air.sink_permille, v.air.turn_rate}) w.put_i32(f);
            w.put_u8(v.air.runway_surface);
            w.put_u16(v.air.runway_tiles);
        }
    }
    w.put_u32(static_cast<u32>(content.cargo.size()));
    for (const CargoType& c : content.cargo) {
        w.put_str(c.id);
        for (const i32 f : {c.rate_milli, c.base_m, c.fast_ticks, c.slow_ticks, c.floor_permille, c.mass_kg, c.handling, c.patience_ticks}) w.put_i32(f);
        w.put_u8(c.cls);
    }
    w.put_u32(static_cast<u32>(content.bridges.size()));
    for (const BridgeKind& b : content.bridges) {
        w.put_str(b.id);
        for (const i32 f : {b.price_tile, b.price_level, b.max_height, b.top_speed_mm_s, b.abutment_mm}) w.put_i32(f);
    }
    if (!content.industries.empty()) {
        w.put_u32(static_cast<u32>(content.industries.size()));
        for (const IndustryType& t : content.industries) {
            w.put_str(t.id);
            w.put_u8(static_cast<u8>(t.kind));
            w.put_u8(t.fp_w);
            w.put_u8(t.fp_h);
            for (const std::vector<CargoAmount>* list : {&t.produce, &t.inputs, &t.outputs}) {
                w.put_u32(static_cast<u32>(list->size()));
                for (const CargoAmount& ca : *list) {
                    w.put_i16(ca.cargo);
                    w.put_i32(ca.amount);
                }
            }
            w.put_i32(t.capacity);
            w.put_u32(static_cast<u32>(t.accepts.size()));
            for (const i16 c : t.accepts) w.put_i16(c);
            for (const i32 f : {static_cast<i32>(t.year_from), static_cast<i32>(t.year_to), t.density, t.town_min, t.town_max, t.apart, t.near_water, t.woods, t.supply_min, t.supply_max}) w.put_i32(f);
            w.put_bool(t.hills);
            w.put_u32(static_cast<u32>(t.era.size()));
            for (const auto& e : t.era) {
                w.put_i32(e.first);
                w.put_i32(e.second);
            }
        }
    }
    if (!content.tiers.empty()) {
        w.put_u32(static_cast<u32>(content.tiers.size()));
        for (const TierRules& t : content.tiers) {
            w.put_str(t.id);
            w.put_i64(t.start_money);
            for (const i32 v : {t.build_permille, t.running_permille, t.upkeep_permille, t.income_permille, t.rating_start, t.rating_floor, t.natural_service}) w.put_i32(v);
            w.put_i32(t.recall_fee_permille);
            w.put_bool(t.auto_resolve);
            w.put_u8(t.breakdowns);
            for (const i32 v : {t.ind_decline_unserved, t.ind_decline_dropped, t.ind_warn_years}) w.put_i32(v);
            w.put_bool(t.ind_keep_last);
        }
        w.put_i16(content.default_tier);
    }
    if (!content.eras.empty() || !content.paces.empty()) {
        w.put_u32(static_cast<u32>(content.eras.size()));
        for (const EraDef& e : content.eras) {
            w.put_str(e.id);
            w.put_i32(e.from_year);
        }
        w.put_u32(static_cast<u32>(content.paces.size()));
        for (const PaceDef& pc : content.paces) {
            w.put_str(pc.id);
            w.put_i32(pc.ticks_per_year);
        }
        w.put_u32(static_cast<u32>(content.available.size()));
        for (const auto& a : content.available) {
            w.put_str(a.first);
            w.put_i32(a.second);
        }
    }
    if (!content.airports.empty()) {
        w.put_u32(static_cast<u32>(content.airports.size()));
        for (const AirportLayout& l : content.airports) {
            w.put_str(l.id);
            for (const i32 f : {l.year_from, static_cast<i32>(l.surface), static_cast<i32>(l.w), static_cast<i32>(l.h), static_cast<i32>(l.rw_x0), static_cast<i32>(l.rw_w),
                                static_cast<i32>(l.rw_y0), static_cast<i32>(l.rw_len), static_cast<i32>(l.noise_side), static_cast<i32>(l.noise_end), l.price,
                                static_cast<i32>(l.hangar_x), static_cast<i32>(l.hangar_y)})
                w.put_i32(f);
            w.put_bytes(l.grid.data(), l.grid.size());
        }
    }
    content.hash = h.finish();
}

namespace content_impl {

struct ContentFile {
    const char* name;
    bool required;
    bool (*load)(std::string_view, Content&, std::string*);
};
// Every content file, in the order they must be read: a later file may name what an earlier
// one defines (the vehicles name their cargo). A new content file is added here and nowhere else.
constexpr ContentFile kContentFiles[] = {
    {"tiers.wbdata", false, load_tiers_text},
    {"eras.wbdata", false, load_eras_text},
    {"cargo.wbdata", false, load_cargo_text},
    {"bridges.wbdata", false, load_bridges_text},
    {"industries.wbdata", false, load_industries_text},
    {"objects.wbreg", true, load_objects_text},
    {"vehicles.wbveh", true, load_vehicles_text},
    {"airports.wbdata", false, load_airports_text},
};

bool read_from_dir(void* user, const char* name, std::string& out) {
    const std::string path = std::string(static_cast<const char*>(user)) + "/" + name;
    return read_file(path.c_str(), out);
}

} // namespace content_impl

int content_file_count() { return static_cast<int>(sizeof(content_impl::kContentFiles) / sizeof(content_impl::kContentFiles[0])); }
const char* content_file_name(int index) { return index >= 0 && index < content_file_count() ? content_impl::kContentFiles[index].name : ""; }

ContentPtr load_content(ContentReadFn read, void* user, std::string* err) {
    auto content = std::make_shared<Content>();
    std::string text;
    for (const content_impl::ContentFile& f : content_impl::kContentFiles) {
        text.clear();
        if (!read(user, f.name, text)) {
            if (!f.required) continue;
            text_error(err, 0, std::string("cannot read ") + f.name);
            return nullptr;
        }
        if (!f.load(text, *content, err)) {
            if (err != nullptr) *err = std::string(f.name) + ": " + *err;
            return nullptr;
        }
    }
    finish_content(*content);
    return content;
}

ContentPtr load_content_dir(const char* dir, std::string* err) {
    return load_content(content_impl::read_from_dir, const_cast<char*>(dir), err);
}

} // namespace wb
