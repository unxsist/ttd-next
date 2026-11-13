#include "wb/content.h"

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
        } else if (k == "asset") {
            v.asset = std::string(ln[1]);
        } else if (k == "role") {
            if (!content_impl::role_from(ln[1], v.role)) return text_error(err, ln.line_no, "unknown role");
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
            if (field == nullptr) return text_error(err, ln.line_no, "unknown vehicle attribute");
            if (!parse_i32(ln[1], *field) || *field < 0) return text_error(err, ln.line_no, "bad number");
        }
    }
    if (open) return text_error(err, sc.line_no(), "vehicle block not closed with 'end'");
    return true;
}

void finish_content(Content& content) {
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
    }
    content.hash = h.finish();
}

ContentPtr load_content_dir(const char* dir, std::string* err) {
    auto content = std::make_shared<Content>();
    std::string path;
    std::string text;
    path = std::string(dir) + "/objects.wbreg";
    if (!read_file(path.c_str(), text)) {
        text_error(err, 0, "cannot read " + path);
        return nullptr;
    }
    if (!load_objects_text(text, *content, err)) {
        if (err != nullptr) *err = path + ": " + *err;
        return nullptr;
    }
    path = std::string(dir) + "/vehicles.wbveh";
    if (!read_file(path.c_str(), text)) {
        text_error(err, 0, "cannot read " + path);
        return nullptr;
    }
    if (!load_vehicles_text(text, *content, err)) {
        if (err != nullptr) *err = path + ": " + *err;
        return nullptr;
    }
    finish_content(*content);
    return content;
}

} // namespace wb
