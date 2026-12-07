// The game's one door to the core (core/, namespace wb): plain C++, no engine types, exported from WaybillCore.
//
// The core owns all game state (the project notes hard rule 2). The game reads it through here to draw, and sends commands
// through here. Everything is copied into the plain structs below, so the game module never calls a core function
// itself (the core's non-inline functions are not exported from the WaybillCore DLL in editor builds).
//
// Units: tiles (x east, y north) and height levels, as the core. Prices in the core's money units.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// WAYBILLCORE_API is DLLEXPORT / DLLIMPORT in an editor build. The facade's own file includes no engine header, so the
// two words Unreal's platform headers define are given here the same way.
#if defined(_MSC_VER) && !defined(DLLEXPORT)
#define DLLEXPORT __declspec(dllexport)
#define DLLIMPORT __declspec(dllimport)
#endif
#ifndef WAYBILLCORE_API
#define WAYBILLCORE_API
#endif

namespace wbg
{
	using i32 = int32_t;
	using i64 = int64_t;
	using u8 = uint8_t;
	using u32 = uint32_t;
	using u64 = uint64_t;

	/** The six track pieces of a tile (docs/steps/1a section 3), as bits of a mask. */
	enum Piece : u8 { PieceWE = 0, PieceSN = 1, PieceSW = 2, PieceSE = 3, PieceNW = 4, PieceNE = 5, PieceCount = 6 };

	/** One tile as the game draws it. */
	struct Tile
	{
		u8 pieces = 0;          // bit per Piece
		u8 trees = 0;           // 0..4
		u8 tree_kind = 0;       // 0..2 broadleaf, 3 conifer
		bool water = false;     // all four corners at level 0
		bool shore = false;     // land next to water with some corner at 0
		bool bridge_head = false;
		bool tunnel_mouth = false;
		bool foundation = false;    // some piece does not lie on the natural ground
		bool under_bridge = false;
		u32 structure = 0;      // the bridge or tunnel id of a head or mouth
		u32 station = 0;        // 1b: a platform tile of this station
		u32 depot = 0;          // 1b: a depot tile
		// world (night of 2026-11-22): scenery the map maker lays out; nothing grows or changes
		bool river_bank = false;    // land beside a river (banks, reeds)
		bool river = false;     // a river runs here (WbWorld draws its channel; the land is not drawn on it)
		bool road = false;      // a road tile (a level crossing has pieces too)
		bool house = false;     // a house, church, town hall or square
		u8 rocks = 0;           // rocks on the tile (0 none)
		u32 town = 0;           // the town a road or house belongs to
		u32 works = 0;          // 2a: a camp or works stands here (its id; also in structure)
		u8 field = 0;           // fields (docs/rules/12-fields.md): a farm field's crop + 1 (0 none); see Core::field
		/** Taken by scenery the plants keep off: a road, a house or a river (rocks keep their own patch). */
		bool taken() const { return river || road || house; }
	};

	/** One part of the track kit placed on a tile (wb::present): kind, start of its centre line, heading, heights. */
	enum class PartKind : u8 { CoreStraight, CoreDiag, H0, H45L, H45R, H90L, H90R, Buffer, Count };
	struct Part
	{
		PartKind kind = PartKind::CoreStraight;
		u8 piece = 0;
		float x = 0, y = 0;         // start of the centre line, tiles
		float z0 = 0, z1 = 0;       // formation height at start and end, levels
		float yaw_deg = 0;          // heading at the start, degrees counter-clockwise from east
		float pitch_deg = 0;
		float length = 0;           // line length, tiles
	};

	/** Heads a (west or south) and b; axis 0 along x, 1 along y. ramp: that head is a flat tile at deck-1 carrying a ramp. */
	struct Bridge { u32 id = 0; i32 ax = 0, ay = 0, bx = 0, by = 0; u8 axis = 0; i32 deck = 0; bool ramp_a = false, ramp_b = false; u8 kind = 0; /* step 3: 0 girder, 1 brick viaduct */ };
	struct Tunnel { u32 id = 0; i32 ax = 0, ay = 0, bx = 0, by = 0; u8 axis = 0; i32 level = 0; };

	/** A bridge as drawn (wb::present::bridge_view). Directions are Dir8: 0 E, 1 NE, 2 N, ... counter-clockwise. */
	struct BridgeHeadView { i32 x = 0, y = 0; bool ramp = false; u8 toward_span = 0; float z_outer = 0; };
	struct BridgeSpanView { i32 x = 0, y = 0; float ground_low = 0, ground_high = 0; bool water = false; };
	struct BridgeView { u32 id = 0; u8 axis = 0; float deck_z = 0; BridgeHeadView heads[2]; std::vector<BridgeSpanView> span; u8 kind = 0; /* step 3: 1 a brick viaduct */ std::vector<std::pair<i32, i32>> piers; /* step 3: a viaduct's pier tiles (x, y) */ };
	struct TunnelPortalView { i32 x = 0, y = 0; u8 facing = 0; float z = 0; };
	struct TunnelView { u32 id = 0; u8 axis = 0; TunnelPortalView portals[2]; i32 length = 0; };

	/** One vehicle of a train, posed on the rounded line (wb::present): the middle of the vehicle on the formation. */
	enum class VehicleKind : u8 { TankEngine = 0, OpenWagon = 1, Coach = 2, TenderEngine = 3, CoveredVan = 4, LogWagon = 5 /* 2a */,
		CoalWagon = 6, OreWagon = 7, FlatWagon = 8, GoodsEngine = 9 /* 2b */,
		ClayWagon = 10, ExpressEngine = 11, ExpressTender = 12, HeavyEngine = 13, HeavyTender = 14 /* step 3 */,
		Wagtail = 15, Swift = 16, SwiftRear = 17, Godwit = 18, GodwitRear = 19, TankWagon = 20, CementHopper = 21 /* step 4a: rule 26 */, Count = 22 };
	inline bool is_engine(VehicleKind k) { return k == VehicleKind::TankEngine || k == VehicleKind::TenderEngine || k == VehicleKind::GoodsEngine || k == VehicleKind::ExpressEngine || k == VehicleKind::HeavyEngine
		|| k == VehicleKind::Wagtail || k == VehicleKind::Swift || k == VehicleKind::Godwit; }
	/** Step 3: a tender (the Lapwing's, the Heron's): a vehicle of its own, always right behind its engine; not a wagon.
	 *  Step 4a: the rear half of a twin-unit diesel (the Swift's, the Godwit's) is one too (rule 26). */
	inline bool is_tender(VehicleKind k) { return k == VehicleKind::ExpressTender || k == VehicleKind::HeavyTender || k == VehicleKind::SwiftRear || k == VehicleKind::GodwitRear; }
	/** Step 4a: the rear half of a twin-unit diesel (drawn as its front half turned round). */
	inline bool is_rear_half(VehicleKind k) { return k == VehicleKind::SwiftRear || k == VehicleKind::GodwitRear; }
	/** Step 4a: an engine that burns diesel (rule 27). */
	inline bool is_diesel(VehicleKind k) { return k == VehicleKind::Wagtail || k == VehicleKind::Swift || k == VehicleKind::Godwit || k == VehicleKind::SwiftRear || k == VehicleKind::GodwitRear; }
	/** in_depot: behind the depot's doors (drawn hidden). travelled: tiles the train has run (wheels and rods). */
	struct Vehicle { VehicleKind kind = VehicleKind::TankEngine; float x = 0, y = 0, z = 0; float yaw_deg = 0, pitch_deg = 0; bool in_depot = false; float travelled = 0; float roll_deg = 0; /* 1c: a wreck tipped over */ };
	struct Train { u32 id = 0; std::vector<Vehicle> vehicles; float speed_tiles_per_s = 0; i32 head_x = 0, head_y = 0; u32 depot = 0; };

	// ---- 1b: stations, depots, vehicles, orders ----
	/** Edges as the core: 0 W, 1 E, 2 S, 3 N. Axis 0 along x (W-E), 1 along y (S-N). */
	struct Station { u32 id = 0; std::string name; };
	struct PlatformView
	{
		i32 x = 0, y = 0; u32 station = 0; u8 axis = 0; float z = 0; bool foundation = false;
		bool end_back = false, end_front = false, side_lo = false, side_hi = false;
		i32 row = 0, rows = 1, pos = 0, length = 1;
	};
	struct StationView { u32 id = 0; std::string name; std::vector<PlatformView> tiles; i32 lo_x = 0, lo_y = 0, hi_x = 0, hi_y = 0; float sign_x = 0, sign_y = 0, sign_z = 0; };
	struct DepotView { u32 id = 0; i32 x = 0, y = 0; u8 exit = 1; float yaw_deg = 0, z = 0; bool foundation = false; i32 trains_inside = 0; };
	enum class OrderKind : u8 { Station = 0, Depot = 1 };
	struct Order { OrderKind kind = OrderKind::Station; u32 target = 0; bool non_stop = true; bool full_load = false; /* 2a */ };
	/** The status keys of a train (the game makes the sentence): see TrainInfo::status. */
	enum class TrainStatus : u8 { NoOrders = 0, Heading = 1, Standing = 2, Stopped = 3, InDepot = 4, NoWay = 5, HeadingDepot = 6, NoWayDepot = 7 };
	struct TrainInfo
	{
		u32 id = 0;                         // 0: no such train. Its number too ("Train 3").
		std::vector<VehicleKind> vehicles;  // front to back
		bool has_engine = false, stopped = false, standing = false, lost = false;
		u32 depot = 0, depot_moving = 0;
		i32 current_order = 0, order_count = 0;
		u32 stops = 0;
		i32 top_speed_kmh = 0, power_kw = 0, weight_t = 0;
		i64 value = 0;
		TrainStatus status = TrainStatus::NoOrders;
		u32 status_station = 0, status_depot = 0;
		bool crawling = false;              // 2b: out of coal, at a fraction of its speed
	};
	struct VehicleModel { VehicleKind kind = VehicleKind::TankEngine; std::string key, name; bool engine = false; i64 price = 0; i32 top_speed_kmh = 0, power_kw = 0, weight_t = 0; };

	// ---- world: rivers, rocks and small towns (the notes of step night-world) ----
	/** Edges as everywhere: bit 0 W, 1 E, 2 S, 3 N. */
	struct RiverTile
	{
		i32 x = 0, y = 0;
		u8 links = 0;           // the edges the water runs through (in, out, and at a mouth into the lake or off the map)
		u8 out = 0xFF;          // the edge the water leaves by
		bool rapid = false;     // the tile slopes straight down towards out
		bool spring = false, mouth = false;
		float ground[4] = { 0, 0, 0, 0 };   // the land at the corners SW, SE, NW, NE (levels)
		float z[4] = { 0, 0, 0, 0 };        // the water's surface at the corners (levels)
		float flow_yaw_deg = 0;
	};
	struct RoadTile
	{
		i32 x = 0, y = 0;
		u8 links = 0;           // bit per edge with road towards it
		u8 dead_ends = 0;       // linked edges where the road stops (rounded off)
		u32 town = 0;           // the town's id
		bool town_street = false;   // a town street (MI_RoadTown); else a lane or country road (MI_Road)
		bool crossing = false;  // a level crossing: track crosses here
		u8 rail_axis = 0;       // the crossing's track: 0 W-E, 1 S-N
		float crossing_yaw_deg = 0;
		float z_mid = 0;
		u8 variant = 0;
	};
	enum class HouseKind : u8 { Cottage = 0, Terrace = 1, Shop = 2, Inn = 3, Farm = 4, Church = 5, TownHall = 6, Square = 7, Count = 8 };
	struct House { i32 x = 0, y = 0; HouseKind kind = HouseKind::Cottage; u8 facing = 1; float yaw_deg = 0, z = 0; u32 town = 0; u32 variant = 0; u8 zone = 0;
		bool site = false; float site_progress = 0; /* 2b: a building site: kind is what it becomes, progress 0..1 */
		u8 age = 1; /* step 3: the age it was built (or re-dressed) in: 2 the second age's look (HouseInfo::age) */
		bool flats = false; /* step 4a: a terrace of the third age built as a block of flats (rule 26), when the core says so */ };
	/** fields (docs/rules/12-fields.md): a farm field on a land tile. crop: 0 wheat, 1 barley, 2 green, 3 ploughed, 4 hay,
	 *  5 pasture. edge[e] by edge (0 W, 1 E, 2 S, 3 N): 0 none, 1 hedge, 2 fence, 3 wall, 4 gate (each shared edge is given
	 *  to one tile only). */
	struct Field { bool field = false; u8 crop = 0; bool rows_y = false; u32 block = 0; u8 variant = 0; u8 edge[4] = { 0, 0, 0, 0 }; u8 edge_tree = 0; u8 stooks = 0; bool haystack = false; };
	struct Rocks { i32 x = 0, y = 0; i32 count = 0; float px = 0, py = 0, z = 0, yaw_deg = 0, scale = 1; u8 variant = 0; };
	/** size: 0 hamlet, 1 village, 2 small town. The label hangs at label_x/y/z (tiles, levels). */
	struct Town { u32 id = 0; std::string name; i32 cx = 0, cy = 0; u8 size = 0; i32 houses = 0; i32 lo_x = 0, lo_y = 0, hi_x = 0, hi_y = 0; float label_x = 0, label_y = 0, label_z = 0; };

	/** What a command would do or did (wb::Outcome, copied). */
	struct TileRef { i32 x = 0, y = 0; };
	struct PieceRef { i32 x = 0, y = 0; u8 piece = 0; i32 reason = 0; };
	// ---- 1c: signals (the notes of step 1c-signals, docs/rules/14-signals.md, core/include/wb/signals.h) ----
	/** The kinds, as TTD's: block, the three pre-signals, the path signal and the one-way path signal. */
	enum class SignalKind : u8 { Block = 0, Entry = 1, Exit = 2, Combo = 3, Path = 4, PathOneWay = 5, Count = 6 };
	/** Facing bits: 1 the trains running the piece forward (its first edge to its second, as Piece names them: WE runs
	 *  W to E, SN S to N, SW S to W, SE S to E, NW W to N, NE E to N), 2 backward, 3 both (block kinds only). */
	struct SignalAt { i32 x = 0, y = 0; u8 piece = 0; SignalKind kind = SignalKind::Path; u8 facing = 1; };
	/** One signal direction as drawn: the post's foot (tiles, levels) on the right of its trains, its face's yaw
	 *  (towards those trains, degrees counter-clockwise from east), its aspect. */
	struct SignalView
	{
		i32 x = 0, y = 0; u8 piece = 0; SignalKind kind = SignalKind::Path;
		bool backward = false, two_way = false, green = false;
		u32 train = 0;
		float px = 0, py = 0, pz = 0, yaw_deg = 0;
	};
	/** A piece some train's reserved path holds. */
	struct ReservedPiece { i32 x = 0, y = 0; u8 piece = 0; u32 train = 0; bool backward = false; };
	/** One signal the junction helper would place, and why (one short English sentence). */
	struct SuggestedSignal { SignalAt signal; u8 why = 0; std::string reason; bool exists = false; };
	struct Suggestion
	{
		u8 layout = 0;                      // 0 none, 1 junction, 2 passing loop, 3 terminus, 4 through station, 5 line, 6 unusual, 7 single line (no room to pass)
		bool known = false;                 // the helper knows this layout
		std::string text;                   // one sentence about the layout ("This layout is unusual: ...")
		std::vector<SuggestedSignal> signals;
		std::vector<SignalAt> remove;       // signals it would take away (inside a junction)
		std::vector<TileRef> area;          // the tiles it looked at (outlined while pointing)
		// signals-2 (2b, docs/rules/14-signals.md): the passing place the helper would build with the signals (a second
		// platform at a one-platform terminus: layout 3; a passing loop on a single line: layout 2). PlaceSuggested
		// builds all of it; preview(PlaceSuggested) gives the ghost and the cost. Layout 7: a single line with no room
		// for a passing place: what is in the way (a reason's key and sentence) and where.
		std::vector<PieceRef> track, platforms;
		u32 station = 0;
		bool builds = false;
		std::string blocked_key, blocked_text;
		i32 blocked_x = 0, blocked_y = 0;
	};
	/** A hint when trains block each other: kind 0 deadlock, 1 long wait, 2 no route, 3 no safe place, 4 crash, 5 depot
	 *  blocked; the sentence, the place, the trains, and the helper's fix when it knows one. */
	struct Hint { u32 id = 0; u8 kind = 0; std::string text; i32 x = 0, y = 0; std::vector<u32> trains; bool has_fix = false; i32 fix_x = 0, fix_y = 0; u32 locked_by = 0; /* 2a: the research node its fix waits on */ };
	/** A crash whose wreck is on the track: where, which trains, the news sentence, its vehicles as they lie. */
	struct Wreck { u32 id = 0; i32 x = 0, y = 0; std::vector<u32> trains; std::string text; std::vector<Vehicle> vehicles; i32 clear_in = 0; };

	struct PointMove { i32 x = 0, y = 0; i32 from = 0, to = 0; };
	/** 2a: a count of one good (0 logs, 1 timber, ...), what a refused command lacks, a works in an outcome. */
	struct GoodCount { u8 good = 0; i64 count = 0; };
	struct GoodShort { u8 good = 0; i64 need = 0, have = 0; };
	/** kind: 0 camp, 1 sawmill (wb::WorksKind). x, y: its south-west tile. */
	struct WorksAt { u32 id = 0; u8 kind = 1; i32 x = 0, y = 0; u8 w = 3, h = 2; bool rotated = false; };
	struct PointRefusal { i32 x = 0, y = 0; i32 reason = 0; };
	struct Price
	{
		i64 track = 0, foundation = 0, trees = 0, land = 0, bridge = 0, tunnel = 0, removal = 0, station = 0, depot = 0, vehicles = 0;
		i64 rocks = 0;      // world: clearing rocks
		i64 fields = 0;     // fields: clearing farm fields
		i64 signals = 0;    // 1c
		i64 total() const { return track + foundation + trees + land + bridge + tunnel + removal + station + depot + vehicles + rocks + fields + signals; }
	};
	struct Result
	{
		bool ok = false;
		i32 reason = 0;                     // 0 none
		std::string text;                   // the reason as one English sentence (the game translates it whole)
		std::string key;                    // the reason's stable key ("wrong_slope")
		Price price;
		std::vector<PieceRef> pieces_added, pieces_removed, pieces_refused;
		std::vector<PointMove> points_moved;
		std::vector<PointRefusal> points_refused;
		std::vector<TileRef> trees_cleared, foundations_added, tiles_changed, tiles_refused;
		std::vector<Bridge> bridges_added, bridges_removed;
		std::vector<Tunnel> tunnels_added, tunnels_removed;
		std::vector<u32> trains_added, trains_removed;
		// 1b
		std::vector<PieceRef> platforms_added, platforms_removed;
		std::vector<DepotView> depots_added, depots_removed;
		std::vector<Station> stations_added, stations_removed;
		u32 station = 0;    // the station a BuildStation builds or joins
		u32 train = 0;      // the train a vehicle command made or changed
		// world
		std::vector<TileRef> rocks_cleared;     // rock tiles a build clears (drawn away in the preview)
		std::vector<TileRef> fields_cleared;    // fields: field tiles a build or a land change clears
		std::vector<TileRef> crossings_added;   // road tiles a track drag turns into level crossings
		std::vector<TileRef> crossings_removed; // crossings whose track goes (the road stays)
		// 1c
		std::vector<SignalAt> signals_added, signals_removed;
		// 2a: the chain (docs/rules/16-goods-and-stock.md, 17-research.md)
		std::vector<GoodCount> cost;        // what it costs in goods (empty: free, a basic)
		std::vector<GoodShort> missing;     // refused for want of goods: "needs 12, you have 5" (key "not_enough_goods")
		u32 locked_by = 0;                  // refused because this research node has not opened (key "locked"; 0 none)
		std::vector<WorksAt> works_added, works_removed;
	};

	enum class CmdKind : u8
	{
		Raise, Lower, BuildTrack, RemoveTrack, BuildBridge, RemoveBridge, BuildTunnel, RemoveTunnel, PlaceTrain, RemoveTrain,
		// 1b
		BuildStation, RemoveStation, BuildDepot, RemoveDepot, RenameStation, BuyVehicle, SellVehicle, CloneTrain, StartStopTrain,
		TurnRound, SendToDepot, AddOrder, RemoveOrder, SkipOrder, SetOrderNonStop,
		// 1c
		BuildSignal, BuildSignals, RemoveSignal, RemoveSignals, PlaceSuggested,
		// 2a: the chain. PlaceWorks: x, y the footprint's lowest corner tile, dir the quarter turns, target the works kind.
		// RemoveWorks: x, y a tile of it. SetFullLoad: id the train, index the order line, flag on. SelectResearch: index
		// the node. SetSandbox: flag on.
		PlaceWorks, RemoveWorks, SetFullLoad, SelectResearch, SetSandbox
	};
	struct Cmd
	{
		CmdKind kind = CmdKind::Raise;
		std::vector<TileRef> points;    // raise and lower: the grid points of a drag, in order
		i32 x = 0, y = 0;               // the start tile, a head or mouth, the train's tile
		i32 x1 = 0, y1 = 0;             // the end tile of a drag, the other head
		u8 piece = 0;                   // the first piece of a track line; the piece a train is put on
		bool reverse = false;           // a train heading backward along its piece
		u32 id = 0;                     // a train to remove; 1b: the train, station or depot a command is about
		// 1b
		u8 dir = 0;                     // a station's axis (0 x, 1 y); a depot's exit edge (0 W, 1 E, 2 S, 3 N)
		u32 target = 0;                 // an order's station or depot; a clone's depot; a vehicle kind to buy
		i32 index = -1;                 // an order line (-1: the end / the next)
		bool flag = false;              // stop (StartStop), last only (Sell), non-stop (SetOrderNonStop), depot order (AddOrder)
		std::string text;               // a station's new name
		// 1c: signals. BuildSignal: x, y, piece, sig_kind, dir = facing bits (1 forward, 2 backward, 3 both); a signal
		// already there is changed to that kind and facing. BuildSignals: the drag from (x, y) towards (x1, y1) along the
		// line that starts with piece, every index tiles. RemoveSignal(s) the same. PlaceSuggested: the helper at (x, y).
		u8 sig_kind = 0;
		u8 bridge_kind = 0;             // step 3: BuildBridge's kind (0 a girder bridge, 1 a brick viaduct)
	};

	// ---- 2a: the chain (core/include/wb/chain.h, docs/rules/16-goods-and-stock.md, 17-research.md) ----
	/** A kind of works: 0 the woodcutters' camp (a source on the map), 1 the sawmill (placed by the player). */
	struct WorksKindInfo { u8 kind = 0; std::string key, name; bool source = false; u8 w = 2, h = 2; std::vector<GoodCount> takes, makes; i32 ticks_per_unit = 0; i32 pile_cap = 0; };
	/** A camp or works: input (goods delivered, waiting to be worked), output (its own pile), stations that reach it. */
	/** Step 3 (rule 22): one input of a works, for the chip's wells: lacking (less than a unit), recent (set down lately). */
	struct InputInfo { u8 good = 0; i32 pile = 0; bool recent = false, lacking = false; };
	struct WorksInfo
	{
		u32 id = 0; u8 kind = 0; i32 x = 0, y = 0; u8 w = 2, h = 2; bool rotated = false; i32 level = 0;
		std::vector<GoodCount> input, output; bool working = false; i64 made = 0;
		std::vector<u32> stations; u32 sends_to = 0;
		// 2b: a source asleep until this node opens; the goods a works has none of; its rate; a source a train has served
		u32 locked_by = 0; std::vector<u8> lacks; i32 per_minute = 0; bool served = false;
		u8 stall = 0;     // ui-panels (2a): wb::Stall, why nothing happens here (1 no station, 2 pile full, 3 no input)
		std::vector<InputInfo> inputs; bool hands_on = false; u8 age = 1;     // step 3
		// 3b (docs/rules/25-works-on-the-map.md): placed by the player (removable); else of the map, placed_age the pass
		// that placed it (1 the map maker, 2 the turn); quiet: nobody has fed it yet (no smoke, crew, sound)
		bool founded = true; u8 placed_age = 0; bool quiet = false;
	};
	struct StationCargo { u32 station = 0; std::vector<GoodCount> waiting; std::vector<u32> reaches; std::vector<u8> gives, takes; u8 stall = 0; /* ui-panels: 4 reaches nothing */ };
	struct VehicleLoad { VehicleKind kind = VehicleKind::TankEngine; bool carries = false; u8 good = 0; i32 amount = 0, capacity = 0; u32 from = 0; /* n5-first: the station its load was taken on at (never unloaded there); 0 empty */ };
	struct TrainLoad { std::vector<VehicleLoad> vehicles; bool unloading = false, loading = false, waiting_full_load = false; bool waiting_turn = false; u8 stall = 0; /* ui-panels: 5 nothing fits, 6 waits its turn */ };
	/** kind: 0 made, 1 trains running, 2 towns linked, 3 stations, 4 trains owned. */
	struct DeedInfo { u8 kind = 0; u8 good = 1; i64 target = 0, progress = 0; bool done = false; u8 works = 0; u8 tier = 0; /* 2b: SourcesServed: the kind of source; TownHouses: the class */ bool since_age = false; /* step 3 */ };
	/** state: 0 later, 1 waiting (can be selected), 2 selected, 3 open. opens: wb::Unlock (0 signals, 1 tender engine,
	 *  2 long bridges, 3 tunnels). */
	struct NodeInfo { u32 id = 0; std::string key, name; u8 state = 0; i32 col = 0, row = 0; std::vector<u32> after; std::vector<u8> opens; std::vector<DeedInfo> deeds; u64 opened_tick = 0; u8 age = 1; bool gate = false; /* 2b */ };
	/** The core's chain event kinds (wb::ChainEventKind) by name, as ChainEventInfo::kind carries them. */
	enum ChainEv : u8 { EvFirstArrival = 0, EvFirstMade = 1, EvNodeOpened = 2, EvTownGrew = 3, EvHouseBuilt = 4, EvAgeClosed = 5, EvCoalOut = 6, EvCoalBack = 7,
		EvSourceWoke = 8, EvSiteStarted = 9, EvHouseRebuilt = 10, EvCoalLow = 11, /* step 3 */ EvAgeBegan = 12, EvTownRedressed = 13,
		/* 3b */ EvWorksAppeared = 14, /* step 4a (rule 27), as the core numbers them */ EvDieselLow = 15, EvDieselOut = 16, EvDieselBack = 17,
		/* 3d (rule 28) */ EvAskOpened = 18, EvAskMet = 19, EvTownStalled = 20, EvTownReleased = 21, EvStockOwes = 22, EvStockPaid = 23,
		/* 3d round two */ EvTownHemmedIn = 24, EvTownFreed = 25 };
	/** kind: 0 first arrival of a good at a station, 1 a works' first unit, 2 a node opened. */
	struct ChainEventInfo { u64 seq = 0, tick = 0; u8 kind = 0; u8 good = 0; u32 station = 0, works = 0, node = 0, train = 0; i32 x = 0, y = 0; u32 town = 0; u8 tier = 0; /* 2b */ u8 age = 0; i32 count = 0; /* step 3 */
		i32 amount = 0, gift = 0; bool invitation = false; /* 3d: AskOpened/AskMet the ask's amount and gift; StockOwes what is owed */ };

	// ---- 2b: the first age (core/include/wb/age.h; docs/rules/18-fuel.md, 19-passengers-and-towns.md, 20-the-first-age.md) ----
	/** A chip of the stock strip: locked_by the node that brings the good into play (0: in play); low: coal nearly gone. */
	struct StripChipInfo { u8 good = 1; i64 amount = 0; u32 locked_by = 0; bool low = false; i64 owed = 0; /* 3d: a delivery took the stock below nothing (amount < 0): what is owed */ };
	// per_100_tiles is always 0 since fuel is burnt by time (rule 18): per_minute is the figure, in_steam whether it burns now
	struct TrainFuelInfo { bool burns = false; u8 good = 2; i32 per_100_tiles = 0; bool crawling = false; i64 burnt = 0; i32 per_minute = 0; bool in_steam = false; };
	struct FuelInfo { i64 coal = 0; i32 engines = 0, crawling = 0, burnt_recent = 0, loaded_recent = 0; bool low = false, out = false; i32 minutes_left = -1, burn_per_minute = 0; /* round 2 */ };
	struct StationPeopleInfo { u32 station = 0, town = 0; i32 houses = 0, per_minute = 0, waiting = 0, cap = 0; std::vector<u8> town_takes; };
	/** A town's building site. kind: 0 a house, 1 a piece of street. facing: the edge of the road it fronts (0 W, 1 E, 2 S, 3 N). */
	struct SiteInfo { i32 x = 0, y = 0; u8 kind = 0; u8 house = 0; u8 facing = 1; i32 progress = 0, ticks_left = 0; u64 started_tick = 0; };
	struct TownWantInfo { u8 good = 1; bool wanted = false; i64 delivered = 0; i32 recent = 0; };
	struct TownGrowthInfo
	{
		u32 id = 0; std::string name; i32 cx = 0, cy = 0; u8 tier = 0; u32 houses = 0, tier_from = 0, next_tier_houses = 0;
		i32 growth = 0, growth_need = 0, growth_recent = 0; bool growing = false, blocked = false;
		i64 passengers_in = 0, passengers_out = 0; i32 passengers_recent = 0;
		std::vector<TownWantInfo> wants; u32 wants_locked_by = 0; std::vector<u32> stations; std::vector<SiteInfo> sites;
		u32 built = 0; u64 grew_tick = 0;
		u32 room = 0; bool waits_for_ask = false; u32 gift_left = 0;     // 3d (rule 28): 0, false, 0 off a demand map
		bool hemmed_in = false;     // 3d round two: no room for its next gift: no new ask opens (not rule 19's blocked)
	};
	/** 3d (core/include/wb/demand.h): a town's open ask as shown. good: as everywhere; come 0..amount; gift: houses when met;
	 *  invitation: no station serves the town yet (dimmed); waits: at its room, it waits for this ask (the red edge). */
	struct AskInfo
	{
		u32 town = 0; i32 cx = 0, cy = 0; u8 good = 1; i32 amount = 0, come = 0, gift = 0; bool invitation = false, waits = false;
		u32 number = 1; u64 opened_tick = 0; std::vector<u32> stations, trains;
		bool hemmed_in = false;     // 3d round two: the town has no room for this ask's gift (it stays open and is met)
	};
	struct AgeTotalsInfo { u64 ticks = 0; std::vector<i64> made; i32 nodes_open = 0, nodes_total = 0, trains = 0, stations = 0; u32 largest_town = 0, largest_houses = 0; i64 houses_built = 0, coal_burnt = 0; };
	/** The next step for a node (wb::NextStep): kind 0 none, 1 place a works, 2 serve a source, 3 run a train from it,
	 *  4 deliver a good to a works, 5 a station at a town, 6 a passenger train, 7 the town to grow, 8 more trains,
	 *  9 more stations, 10 another node first, 11 wait. x, y: where to point (-1: nowhere). */
	struct NextStepInfo { u8 kind = 0; u32 node = 0; i32 deed = -1; u32 works = 0; u8 works_kind = 1; u8 good = 1; u32 town = 0, town2 = 0, other_node = 0; i32 x = -1, y = -1; i64 have = 0, need = 0;
		u32 to_works = 0; i32 to_x = -1, to_y = -1; /* 3b: the works of the map its line goes to */ };
	/** What a save holds, without loading it. */
	struct SaveFacts
	{
		bool ok = false; u32 format = 0; u64 seed = 0; i32 w = 0, h = 0; u64 ticks = 0; bool sandbox = false, age = false; i32 age_number = 1; bool age_closed = false;
		i32 nodes_open = 0, nodes_total = 0, trains = 0, stations = 0, towns = 0; std::vector<GoodCount> stock; std::string largest_town; u32 largest_houses = 0;
		bool demand = false;     // 3d: a save of a demand map (format 8)
	};

	/** Changes since a revision: the tiles to draw again. */
	struct Changes { u64 revision = 0; bool all = false; std::vector<TileRef> tiles; bool structures = false; };

	class WAYBILLCORE_API Core
	{
	public:
		Core();
		~Core();
		Core(const Core&) = delete;
		Core& operator=(const Core&) = delete;

		void new_game(u64 seed, i32 w, i32 h);
		/** One tick (30 a second at normal speed). */
		void step();
		u64 tick() const;
		u64 hash() const;
		std::vector<u8> save() const;
		bool load(const std::vector<u8>& bytes);

		i32 width() const;
		i32 height() const;
		/** Height of grid point (x, y), 0 <= x <= width, 0 <= y <= height. */
		i32 point(i32 x, i32 y) const;
		Tile tile(i32 x, i32 y) const;
		u64 revision() const;
		Changes changed_since(u64 revision) const;
		std::vector<Bridge> bridges() const;
		std::vector<Tunnel> tunnels() const;
		BridgeView bridge_view(u32 id) const;
		TunnelView tunnel_view(u32 id) const;
		/** Trains on a tile (for removing one with a click). */
		std::vector<u32> trains_on_tile(i32 x, i32 y) const;

		Result test(const Cmd& cmd) const;
		/** test(cmd), and the state as it would be afterwards kept in preview_core() for drawing the ghost: exactly what
		 *  exec(cmd) would make. */
		Result preview(const Cmd& cmd);
		const Core& preview_core() const;
		Result exec(const Cmd& cmd);
		Result undo();
		Result redo();
		bool can_undo() const;
		bool can_redo() const;

		/** The track drag's first piece (TTD's autorail): press point in the start tile (fx, fy in 0..255) and the tile under
		 *  the pointer now. */
		u8 drag_piece(i32 sx, i32 sy, i32 fx, i32 fy, i32 ex, i32 ey) const;

		/** Drawing (wb::present). */
		void tile_parts(i32 x, i32 y, std::vector<Part>& out) const;
		/** alpha 0..1: how far between this tick and the next to draw. */
		std::vector<Train> trains(float alpha = 0.0f) const;
		i32 train_count() const;

		/** The setting "90-degree turns" (default allowed). */
		void set_allow_90(bool allow);
		bool allow_90() const;
		/** land adjusts (docs/rules/13-land-adjusts.md): the land shapes itself under what is built (a core setting). */
		void set_adjust_land(bool on);
		bool adjust_land() const;

		// ---- 1b ----
		std::vector<Station> stations() const;
		StationView station_view(u32 id) const;
		std::vector<StationView> station_views() const;
		u32 station_at(i32 x, i32 y) const;
		/** The platform on a tile and its place in its station (station 0: none). */
		PlatformView platform(i32 x, i32 y) const;
		std::vector<DepotView> depots() const;
		DepotView depot_view(u32 id) const;
		u32 depot_at(i32 x, i32 y) const;
		std::vector<u32> trains_in_depot(u32 depot) const;
		/** Every train, loose rows of wagons and trains in depots included, by id. */
		std::vector<TrainInfo> train_infos() const;
		TrainInfo train(u32 id) const;
		std::vector<Order> orders(u32 train) const;
		std::vector<u32> trains_calling_at(u32 station) const;
		static const std::vector<VehicleModel>& vehicle_models();
		/** The setting "trains stop only where ordered" (default on). */
		void set_stop_only_where_ordered(bool on);
		bool stop_only_where_ordered() const;

		// ---- world (night of 2026-11-22) ----
		/** The map maker's options for the next new_game (kept in the save). */
		void set_world_options(bool towns, bool rivers);
		bool world_towns() const;
		bool world_rivers() const;
		RiverTile river(i32 x, i32 y) const;
		RoadTile road(i32 x, i32 y) const;
		House house(i32 x, i32 y) const;
		Rocks rocks(i32 x, i32 y) const;
		/** fields: farm fields with towns (tune.txt world.fields), for the next new_game (kept in the save). */
		void set_world_fields(bool fields);
		bool world_fields() const;
		Field field(i32 x, i32 y) const;
		/** world-game, drawing tests only: a made-up town, river and rocks laid over the current map (never in the game
		 *  state, the hash or the rules), until the core's map maker lays out its own. Off by default. */
		void debug_fake_world(bool on);
		std::vector<Town> towns() const;

		// ---- 1c: signals ----
		/** Every signal direction as drawn. */
		std::vector<SignalView> signal_views() const;
		std::vector<SignalAt> signals() const;
		std::vector<SignalAt> signals_on(i32 x, i32 y) const;
		/** The command a click sends (TTD's click and Ctrl+click: a new signal facing the pointer's side, else the next
		 *  facing, or with ctrl the next kind). fx, fy in 1/256 of the tile. False: the tile cannot carry a signal. */
		bool signal_click(i32 x, i32 y, i32 fx, i32 fy, SignalKind kind, bool ctrl, Cmd& out) const;
		/** The piece under the pointer that could carry a signal, and the facing the pointer's side gives. */
		bool signal_piece_at(i32 x, i32 y, i32 fx, i32 fy, u8& piece, u8& facing) const;
		std::vector<ReservedPiece> reserved() const;
		/** The helper's suggestion for the junction, station approach, loop or line at a tile. */
		Suggestion suggest(i32 x, i32 y) const;
		std::vector<Hint> hints() const;
		std::vector<Wreck> wrecks() const;
		bool train_wrecked(u32 train) const;
		/** Why a train stands, in English ("Waiting for Train 4 to clear the junction"); empty when it is not waiting. */
		std::string wait_text(u32 train) const;
		/** True when the core has signals (its implementation is in). */
		static bool has_signals();

		// ---- 2a: the chain ----
		/** The map maker's camps for the next new_game (and the map starts as a game, sandbox off). */
		void set_world_camps(bool camps);
		bool world_camps() const;
		static int good_count();
		static std::string good_key(u8 good);
		static std::string good_name(u8 good);
		static bool good_raw(u8 good);
		i64 stock(u8 good) const;
		std::vector<GoodCount> stock() const;
		std::vector<u8> goods_in_play() const;
		u64 stock_revision() const;
		static WorksKindInfo works_kind(u8 kind);
		std::vector<u8> placeable_works() const;
		// ---- 3b: works on the map (rule 25) ----
		void set_world_works(bool works);
		bool works_map() const;
		// ---- 3d: demand (core/include/wb/demand.h, docs/rules/28-demand.md) ----
		/** Towns ask, for the next new_game (needs works). */
		void set_world_demand(bool demand);
		bool demand_map() const;
		std::vector<AskInfo> asks() const;
		bool town_ask(u32 town, AskInfo& out) const;
		std::vector<u8> askable_goods() const;
		i64 asks_met() const;
		i64 asks_met_this_age() const;
		u64 demand_revision() const;
		static i32 ask_next_ticks();
		u32 start_camp() const;
		u32 start_works() const;
		std::vector<u32> map_works(u8 age) const;
		std::vector<WorksInfo> works() const;
		u32 works_at(i32 x, i32 y) const;
		u64 works_revision() const;
		StationCargo station_goods(u32 station) const;
		std::vector<u32> works_in_reach(i32 x0, i32 y0, i32 x1, i32 y1) const;
		static bool vehicle_carries(VehicleKind k, u8& good, i32& capacity);
		TrainLoad train_cargo(u32 train) const;
		std::vector<NodeInfo> research_nodes() const;
		u32 selected_node() const;
		/** The node that opens an unlock (0 signals, 1 tender engine, 2 long bridges, 3 tunnels), 0 when open. */
		u32 locked_by(u8 unlock) const;
		u32 vehicle_locked_by(VehicleKind k) const;
		u64 research_revision() const;
		std::vector<GoodCount> vehicle_cost(VehicleKind k) const;
		std::vector<ChainEventInfo> chain_events(u64 after_seq) const;
		bool sandbox() const;
		static i32 reach();

		// ---- 2b: the first age ----
		/** The map maker's coal pits and ore mines for the next new_game, and with them the first age's rules (only with camps). */
		void set_world_mines(bool mines);
		bool world_mines() const;
		/** The first age's rules run (a map made with mines). */
		bool age_rules() const;
		static bool good_spent(u8 good);
		static bool good_people(u8 good);
		std::vector<StripChipInfo> stock_strip() const;
		u32 works_locked_by(u8 kind) const;
		static std::vector<u8> player_works();
		std::vector<GoodCount> works_cost(u8 kind) const;
		i32 max_wagons() const;
		i64 max_station_tiles() const;
		static i32 fuel_per_100_tiles(VehicleKind engine, i32 wagons);
		static i32 fuel_per_minute(VehicleKind engine, i32 wagons);     // coal a game minute in steam (rule 18)
		TrainFuelInfo train_fuel(u32 train) const;
		FuelInfo fuel() const;
		StationPeopleInfo station_people(u32 station) const;
		i32 houses_in_reach(i32 x0, i32 y0, i32 x1, i32 y1, u32* town = nullptr) const;
		std::vector<TownGrowthInfo> town_growths() const;
		u64 towns_revision() const;
		static u8 town_tier(u32 houses);
		static u32 tier_houses(u8 tier);
		static int unlock_count();
		static std::string unlock_key(u8 unlock);
		i32 age_number() const;
		bool age_closed() const;
		u64 age_closed_tick() const;
		AgeTotalsInfo age_totals() const;
		static SaveFacts save_info(const std::vector<u8>& bytes);
		NextStepInfo next_step(u32 node) const;
		static i32 crawl_percent();
		static i32 input_pile_shown();

		// ---- step 3: the second age (docs/rules/22 to 24; the core's status the notes of step 3) ----
		/** The present age's gate is open (age_closed keeps speaking of the first age's). */
		bool present_age_closed() const;
		u64 age_began_tick() const;
		/** Seconds of game time since the present age began; -1 in the first age. */
		i64 seconds_since_age_began() const;
		/** One age's nodes open and in all (age 1, 2). */
		AgeTotalsInfo age_totals_of(int age) const;
		/** What a vehicle kind carries in this game now (the covered van bricks from Brick and stone, 30 with Steel wagons). */
		bool vehicle_carries_now(VehicleKind k, u8& good, i32& capacity) const;
		// ---- step 4a: the third age (docs/rules/26-the-third-age.md, 27-diesel.md) ----
		/** How many vehicle kinds the core knows (a kind beyond is never asked of it). */
		static int vehicle_kind_count();
		/** The turn into the third age's focus: the first refinery, its well, the served town nearest them (0 none). */
		struct TurnFocusInfo { u32 works = 0, source = 0, town = 0; };
		TurnFocusInfo turn_focus() const;
		/** Step 4a (s4a-core-e, rule 25 "A station's side"): a plain 4-tile station beside a works or source that builds as
		 *  the land stands: its ends and axis (0 W-E, 1 S-N); with bToward only a side facing (tx, ty). ok false: none. */
		struct StationSideInfo { bool ok = false; i32 ax = 0, ay = 0, bx = 0, by = 0; u8 axis = 0; };
		StationSideInfo station_side(u32 works, bool bToward, i32 tx, i32 ty) const;
		/** One fuel's view (0 coal, 1 diesel); the coal view is fuel(). Diesel's is empty before the core has it. */
		FuelInfo fuel_of(u8 which) const;
		/** The good a fuel is (0 coal: 2; 1 diesel), -1 when the core has no such good. */
		static i32 fuel_good(u8 which);
		/** The node that opens building a kind of bridge (0 girder, 1 viaduct); 0 when open. */
		u32 bridge_kind_locked_by(u8 kind) const;
		/** The tiles of a viaduct where the game draws a brick pier (empty for a girder bridge). */
		std::vector<TileRef> viaduct_piers(u32 bridge) const;
		/** Test hooks for the game's scripts only (never in play): goods into the stock; a node opened at once. */
		void test_grant_stock(u8 good, i64 n);
		/** The core's test fixture saves by name ("m11": step 2b's save five game minutes before its gate), as bytes. */
		static std::vector<u8> test_fixture(const std::string& which);
		bool test_open_node(u32 node);

		/** A line describing a tile for F8's debug.json (heights, pieces, what is above, trains on it): JSON object text. */
		std::string describe(i32 x, i32 y) const;

	private:
		struct Impl;
		std::unique_ptr<Impl> impl;
	};
}
