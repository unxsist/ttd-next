// Content tables loaded from text files in content/: the object registry and
// the vehicle roster. Content is immutable once loaded and shared by pointer.
#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "wb/air.h"
#include "wb/types.h"

namespace wb {

// ---- Map objects -------------------------------------------------------------
enum class ObjCategory : u8 { Building = 0, Nature = 1, Prop = 2, Life = 3, Structure = 4 };

constexpr u8 kObjBlocks = 1;   // has a tile footprint that must be flat and free
constexpr u8 kObjOnWater = 2;  // may stand on water tiles (bridges, boats, weirs)
constexpr u8 kObjEdge = 4;     // an 8 m length of boundary (hedge, fence, wall): runs east-west at rotation 0
constexpr u8 kObjEdgeAssetY = 8; // with kObjEdge: the asset runs along its Y axis at rotation 0 (else along X)

enum ObjSite : u8 { kSiteNone = 0, kSiteSquare = 1, kSiteCorner = 2, kSiteWater = 3, kSiteGreen = 4, kSiteEdge = 5 };

struct ObjectType {
    std::string id;       // registry id, used in map files
    std::string asset;    // asset id for the renderer (defaults to id)
    ObjCategory category = ObjCategory::Prop;
    u8 fp_w = 0;          // footprint in tiles at rotation 0 (x extent, y extent); 0 = none
    u8 fp_h = 0;
    u8 flags = 0;
    u8 height_m = 0;      // rough height, for bridge clearance and the debug viewer
    u8 radius_dm = 0;     // rough radius of a free-standing object (a tree crown), decimetres
    // Houses (and anything else people live or work in):
    u16 population = 0;   // people; they produce passengers and mail
    u8 accept_passengers = 0; // acceptance points: a station accepts a cargo when the buildings
    u8 accept_mail = 0;       // in its reach add up to 100
    i16 accept_cargo = -1;    // the first cargo it takes in (a shop: flour), index into Content::cargo ...
    u8 accept_cargo_points = 0;
    std::vector<std::pair<i16, u8>> accepts; // ... and every one, with its points (docs/core/api.md 15.7)
    u8 accepts_points(int cargo) const {
        for (const auto& a : accepts)
            if (a.first == cargo) return a.second;
        return 0;
    }
    // What towns build (docs/core/api.md 17.5; the era bible, docs/art/eras.md 6):
    u8 height_class = 0;  // 1 to 6 (H1 cottage .. H6 high-rise); 0: towns never build it
    u8 plot = 0;          // PlotKind it suits: 0 housing, 1 centre, 2 industry, 3 station quarter
    i16 year_from = 0;    // the calendar years towns build it in (0: no limit)
    i16 year_to = 0;
    bool keep = false;    // a survivor: never renewed (the church, the inn, the town hall)
    bool main_road = false; // it stands on a main road or an arterial, or in the station quarter (a garage, a car park)
    u16 weight = 100;     // how often towns and the generator pick it among types that fit the same plot (docs/core/api.md 17.5)
    u8 site = 0;          // ObjSite: where a town's generator sets it (the market square, a corner, the water, a green, the edge); 0 by plot
    u16 per_people = 0;   // a town has at most one for every this many people (a cinema, a civic centre); 0 no limit
    bool built_in(i32 year) const { return height_class > 0 && (year_from == 0 || year >= year_from) && (year_to == 0 || year <= year_to); }
};

// ---- Cargo -----------------------------------------------------------------------
constexpr int kMaxCargo = 16; // cargo types a game can have (Content::cargo)

struct CargoType {
    std::string id;       // "passengers", "mail", ...
    std::string name;
    std::string unit;     // "passenger", "bag", "tonne"
    i32 rate_milli = 0;   // payment: thousandths of the currency unit per unit and kilometre
    i32 base_m = 0;       // metres added to every journey (the boarding distance)
    i32 fast_ticks = 0;   // full payment up to this time on board ...
    i32 slow_ticks = 0;   // ... falling over this much more ...
    i32 floor_permille = 0; // ... to this share
    i32 mass_kg = 0;      // per unit
    i32 handling = 0;     // units one vehicle loads or unloads in a loading step (one second)
    i32 patience_ticks = 0; // how long a pick-up may be awaited before the rating suffers
    u8 cls = 0;           // CargoClass: what kind of vehicle carries it (docs/core/api.md 15.7)
};
enum CargoClass : u8 { kCargoPassengers = 0, kCargoMail = 1, kCargoBulk = 2, kCargoPiece = 3, kCargoLiquid = 4, kCargoTimber = 5 };

// ---- Bridge kinds ------------------------------------------------------------------
struct BridgeKind {
    std::string id;       // also the prefix of its art kit: <id>_span, <id>_abutment, ...
    std::string name;
    i32 price_tile = 0;   // per deck tile
    i32 price_level = 0;  // per level of pier height, per tile
    i32 max_height = 0;   // tallest pier, levels
    i32 top_speed_mm_s = 0; // 0 = no limit of its own
    i32 abutment_mm = 0;  // how far each abutment reaches into the bank: the track there must
                          // run straight on from the bridge (the kit's into_bank_m)
};

// ---- Industries (spec 09) ------------------------------------------------------------
enum class IndustryKind : u8 { Primary = 0, Processing = 1, Consumer = 2 };

struct CargoAmount {
    i16 cargo = -1; // index into Content::cargo
    i32 amount = 0;
};

struct IndustryType {
    std::string id;
    std::string name;
    std::string asset;        // what the renderer draws on the footprint (defaults to "industry_" + id)
    IndustryKind kind = IndustryKind::Primary;
    u8 fp_w = 1;              // footprint in tiles, x by y
    u8 fp_h = 1;
    std::vector<CargoAmount> produce; // primary: cargo and its base output, units per economy month
    std::vector<CargoAmount> inputs;  // processing: what one run takes ...
    std::vector<CargoAmount> outputs; // ... and makes
    i32 capacity = 0;                 // processing: runs per economy month at most
    std::vector<i16> accepts;         // consumer: what it takes in (processing takes its inputs)
    // Through the years (docs/mechanics/09-industries.md 7.2): none opens outside its years; its
    // production (primary) or capacity (processing) follows the era curve; it takes a second look.
    i16 year_from = 0, year_to = 0;   // 0: always
    std::vector<std::pair<i32, i32>> era; // (year, permille), ascending; empty: 1000
    std::vector<std::pair<i32, std::string>> assets; // (from year, asset): the first from 0 (the `asset`)
    i32 density = 0;                  // target count per 1,000,000 land tiles (0: placed by the map only)
    // Placement rule (7.6): -1 where it does not apply.
    i32 town_min = -1, town_max = -1, apart = -1, near_water = -1, woods = -1;
    i32 supply_min = -1, supply_max = -1; // a works: an industry making each of its inputs this far off (tiles)
    bool hills = false;
};
// An industry type's era factor (per mille) and look in a year.
i32 industry_era_permille(const IndustryType& t, i32 year);
const std::string& industry_asset(const IndustryType& t, i32 year);

// ---- Eras and paces (content/eras.wbdata) ---------------------------------------------
// The calendar years fall into eras; each brings its own buildings, roads, track and trains
// (the plan, "After M2: the decades"). Eras follow the calendar, never the economy month.
struct EraDef {
    std::string id;   // "victorian", "interwar", "cold_war", "contemporary"
    std::string name;
    i32 from_year = 0; // it begins on 1 January of this year and lasts until the next era begins
};
// How fast the calendar runs, chosen at a new game: ticks per calendar year. The economy month
// stays 3,000 ticks on every pace, so money keeps its feel; the years, the ageing and the eras
// go faster or slower.
struct PaceDef {
    std::string id;   // "long", "normal", "saga"
    std::string name;
    i32 ticks_per_year = 36000;
};

// ---- Difficulty tiers (spec 12 4.2, 06 4.8, 08 4.10) -------------------------------------
// Prices in wb/balance.h are base prices: the Medium tier, factor 1000.
struct TierRules {
    std::string id;           // "cozy", "medium", ...
    std::string name;
    i64 start_money = 0;      // a new company's cash
    i32 build_permille = 1000; // construction and vehicle prices
    i32 running_permille = 1000;
    i32 upkeep_permille = 1000;
    i32 income_permille = 1000;
    i32 rating_start = 600;   // a new station's rating ...
    i32 rating_floor = 100;   // ... and the lowest target it can have
    i32 natural_service = 100; // how a town nobody serves grows (spec 08)
    i32 recall_fee_permille = 0; // lifting a stranded train back into a depot costs this share of its value (spec 10)
    bool auto_resolve = false;   // trains stuck waiting for each other are freed by the game itself (spec 04 4.9)
    u8 breakdowns = 2;           // 0 off, 1 mild (an old train limps at half speed for a while), 2 on (it stops, then limps)
    // Industries through service (docs/mechanics/09-industries.md 4.9, 7.4, 7.5): per mille of base a
    // month lost when unserved or dropped; economy years failing before a closing notice (0 never);
    // the last industry of a type is kept below Hard.
    i32 ind_decline_unserved = 10;
    i32 ind_decline_dropped = 30;
    i32 ind_warn_years = 5;
    bool ind_keep_last = true;
};

// ---- Vehicles ----------------------------------------------------------------
// How a vehicle travels (docs/core/api.md 20.1): its line, its depot and the pool it lives in follow it.
enum Mode : u8 { kModeRail = 0, kModeRoad = 1, kModeWater = 2, kModeAir = 3, kModeCount = 4 };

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
    // Buying and running:
    i32 price = 0;             // to buy
    i32 running_cost = 0;      // per economy year in service
    i16 cargo = -1;            // index into Content::cargo of what it carries, or -1
    i32 capacity = 0;          // units of that cargo
    u8 cab = 0;                // 0 cannot lead a train, 1 can lead facing forward, 2 can lead either way
    bool stays_with_engine = false; // a tender: moves with its engine when the engine runs round
    // Through time (docs/core/api.md 17.2):
    i32 year_from = 0;         // first calendar year it is on sale (0: always)
    i32 year_to = 0;           // last year (0: never withdrawn)
    i32 life_years = 30;       // design life: value, reliability and running cost follow it
    i32 reliability = 900;     // per mille, when new
    u8 traction = 0;           // Traction: what drives it (sound, smoke, looks)
    u8 needs = 0;              // RailKind it must run on: 0 any rail, 1 electrified, 2 high-speed, 3 maglev guideway
    i32 fare_permille = 1000;  // what its passengers pay against an ordinary coach's fare (a premium service: more)
    // What it is for (docs/design/fleet.md 6.3; none of these changes the simulation, nor the content hash):
    std::string duty;          // the role the buy window filters on: express, local, freight, town_bus, lorry, ... ("" not said)
    std::string maker;         // its maker, for the buy window and the Gazette ("" not said)
    std::string successor;     // the vehicle id "Replace with" offers ("" none)
    std::string tender;        // a steam engine's own tender, a vehicle id ("" none)
    // Aircraft (docs/mechanics/18): a second hold (mail), and the flight figures.
    i16 cargo2 = -1;           // index into Content::cargo of the second hold's cargo, or -1
    i32 capacity2 = 0;
    AirSpec air;               // air.runway_tiles > 0 marks an aircraft
    bool is_aircraft() const { return air.runway_tiles > 0; }
    // Other modes (docs/core/api.md 20): a road vehicle, a ship, an aircraft is one row, bought on its own.
    u8 mode = kModeRail;       // Mode
    std::string trailer_asset; // an articulated lorry: its trailer's art, drawn behind the tractor (asset is the tractor)
    i32 trailer_length_mm = 0; // the trailer's length; length_mm is the whole vehicle's, tractor and trailer
    i32 trailer_hitch_mm = 0;  // from the vehicle front to the fifth wheel (the trailer's kingpin)
    // A ship (docs/core/api.md 22.7): its beam, and the shallowest water it may use (WaterClass:
    // 1 canal, 2 river, 3 sea; 0 not a ship). Roster keys `beam <mm>`, `waters canal|river|sea`.
    i32 beam_mm = 0;
    u8 waters = 0;
    bool on_sale(i32 year) const { return (year_from == 0 || year >= year_from) && (year_to == 0 || year <= year_to); }
};

enum Traction : u8 { kTractionNone = 0, kTractionSteam = 1, kTractionDiesel = 2, kTractionElectric = 3, kTractionMaglev = 4 };

struct Content {
    std::vector<ObjectType> objects;
    std::vector<VehicleType> vehicles;
    std::vector<CargoType> cargo;
    std::vector<BridgeKind> bridges;
    std::vector<IndustryType> industries;
    std::vector<TierRules> tiers;
    std::vector<EraDef> eras;      // in order of their years
    std::vector<PaceDef> paces;
    std::vector<AirportLayout> airports; // content/airports.wbdata (docs/mechanics/18 4.1)
    i16 default_pace = -1;
    std::vector<std::pair<std::string, i32>> available; // a thing and the year it can first be built ("track_electric", 1895)
    i16 default_tier = -1; // a new world's tier: the one marked 'default', or -1 when there are none
    i16 passengers = -1; // index of the cargo with id "passengers", or -1
    i16 mail = -1;       // index of the cargo with id "mail", or -1
    u64 hash = 0; // of the parsed tables; part of the state hash

    int find_object(std::string_view id) const;  // -1 if unknown
    int find_vehicle(std::string_view id) const; // -1 if unknown
    int find_cargo(std::string_view id) const;   // -1 if unknown
    int find_bridge(std::string_view id) const;  // -1 if unknown
    int find_industry(std::string_view id) const; // -1 if unknown
    int find_tier(std::string_view id) const;     // -1 if unknown
    int find_pace(std::string_view id) const;     // -1 if unknown
    int find_airport(std::string_view id) const;  // -1 if unknown
    int era_at(i32 year) const;                   // the era a calendar year falls in, or -1 when there are no eras
    i32 available_from(std::string_view what) const; // the first year it can be built; 0 when the content does not say
};

using ContentPtr = std::shared_ptr<const Content>;

// Parsers append to `content`. Call finish_content() once after loading everything.
bool load_objects_text(std::string_view text, Content& content, std::string* err);
bool load_vehicles_text(std::string_view text, Content& content, std::string* err);
bool load_cargo_text(std::string_view text, Content& content, std::string* err);    // before the vehicles
bool load_bridges_text(std::string_view text, Content& content, std::string* err);
bool load_industries_text(std::string_view text, Content& content, std::string* err); // after the cargo
bool load_tiers_text(std::string_view text, Content& content, std::string* err);
bool load_eras_text(std::string_view text, Content& content, std::string* err);
bool load_airports_text(std::string_view text, Content& content, std::string* err);
void finish_content(Content& content);

// The one way to load the game's content. The core knows which files there are and in which
// order they must be read (content_file_name lists them); the caller only says how a file is
// read: `read(user, name, out)` puts the text of content file `name` in `out` and returns
// false when there is no such file. Use this from the game too (from a directory, a package
// or memory), so that a content file added later cannot be forgotten.
using ContentReadFn = bool (*)(void* user, const char* name, std::string& out);
ContentPtr load_content(ContentReadFn read, void* user, std::string* err);
int content_file_count();
const char* content_file_name(int index); // "tiers.wbdata", "eras.wbdata", "cargo.wbdata", "bridges.wbdata", "industries.wbdata", "objects.wbreg", "vehicles.wbveh"

// The same, from the files in directory `dir`.
ContentPtr load_content_dir(const char* dir, std::string* err);

} // namespace wb
