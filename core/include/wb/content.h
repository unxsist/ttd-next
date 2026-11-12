// Content tables loaded from text files in content/: the object registry and
// the vehicle roster. Content is immutable once loaded and shared by pointer.
#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "wb/types.h"

namespace wb {

// ---- Map objects -------------------------------------------------------------
enum class ObjCategory : u8 { Building = 0, Nature = 1, Prop = 2, Life = 3, Structure = 4 };

constexpr u8 kObjBlocks = 1;   // has a tile footprint that must be flat and free
constexpr u8 kObjOnWater = 2;  // may stand on water tiles (bridges, boats, weirs)
constexpr u8 kObjEdge = 4;     // sits on a tile edge midpoint and runs along the edge (hedges, fences, walls)
constexpr u8 kObjEdgeAssetY = 8; // with kObjEdge: the asset runs along its Y axis at rotation 0 (else along X)

struct ObjectType {
    std::string id;       // registry id, used in map files
    std::string asset;    // asset id for the renderer (defaults to id)
    ObjCategory category = ObjCategory::Prop;
    u8 fp_w = 0;          // footprint in tiles at rotation 0 (x extent, y extent); 0 = none
    u8 fp_h = 0;
    u8 flags = 0;
    u8 height_m = 0;      // rough height, for bridge clearance and the debug viewer
    u8 radius_dm = 0;     // rough radius of a free-standing object (a tree crown), decimetres
};

// ---- Vehicles ----------------------------------------------------------------
enum class VehicleRole : u8 { Loco = 0, Tender = 1, Coach = 2, Wagon = 3, Brake = 4 };

// A swivelling truck. The pivot rides on the track centre line.
struct BogieDef {
    i32 pivot_mm = 0;          // from the vehicle front
    i32 wheel_radius_mm = 0;
    std::vector<i32> axle_offsets_mm; // relative to the pivot, positive towards the rear
};

// An axle fixed in the vehicle frame.
struct AxleDef {
    i32 pos_mm = 0;            // from the vehicle front
    i32 wheel_radius_mm = 0;
    bool driver = false;
};

struct VehicleType {
    std::string id;
    std::string name;          // display name
    std::string asset;         // asset id for the renderer (defaults to id)
    VehicleRole role = VehicleRole::Wagon;
    i32 length_mm = 0;         // over couplers; vehicles in a consist touch end to end
    i32 mass_kg = 0;
    i32 power_w = 0;           // 0 for unpowered vehicles
    i32 tractive_n = 0;        // starting tractive effort
    i32 max_speed_mm_s = 0;    // design speed
    i32 brake_mm_s2 = 0;       // service braking deceleration this vehicle can sustain
    i32 guide_front_mm = 0;    // the two points, from the vehicle front, that ride on the
    i32 guide_rear_mm = 0;     // centre line and define the body transform
    std::vector<BogieDef> bogies;
    std::vector<AxleDef> axles;
};

struct Content {
    std::vector<ObjectType> objects;
    std::vector<VehicleType> vehicles;
    u64 hash = 0; // of the parsed tables; part of the state hash

    int find_object(std::string_view id) const;  // -1 if unknown
    int find_vehicle(std::string_view id) const; // -1 if unknown
};

using ContentPtr = std::shared_ptr<const Content>;

// Parsers append to `content`. Call finish_content() once after loading everything.
bool load_objects_text(std::string_view text, Content& content, std::string* err);
bool load_vehicles_text(std::string_view text, Content& content, std::string* err);
void finish_content(Content& content);

// Convenience for tools and tests: loads <dir>/objects.wbreg and <dir>/vehicles.wbveh.
ContentPtr load_content_dir(const char* dir, std::string* err);

} // namespace wb
