// See WbRailSim.h. Plain C++ on purpose: it also builds on the small machine against the core's CMake
// library (tools/rail/check_layout.sh), which is how the layouts below were checked.
#include "WbRailSim.h"
#include "WbProfile.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Containers/StringConv.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

#include "wb/command.h"
#include "wb/track.h"
#if __has_include("wb/road.h")
#include "wb/road.h"
#endif
#include "wb/turtle.h"
#include "wb/present/traffic.h"
#include "wb/present/why.h"
#include "wb/road.h"
#include "wb/water.h"

using namespace wb;

struct FWbRailTurtle
{
	Turtle T;
};

FWbRailSim::FWbRailSim() = default;
FWbRailSim::~FWbRailSim() = default;

bool FWbRailSim::LoadContent(wb::ContentReadFn Read, void* User, std::string& Err)
{
	const wb::ContentPtr Loaded = wb::load_content(Read, User, &Err);
	if (!Loaded) { return false; }
	Building_ = std::make_shared<wb::Content>(*Loaded);   // a copy that can still be patched; FinishContent() seals it
	return true;
}

void FWbRailSim::PatchVehicle(const FWbRailVehiclePatch& Patch)
{
	if (!Building_) { return; }
	for (VehicleType& V : Building_->vehicles)
	{
		if (V.id != Patch.Id) { continue; }
		V.asset = Patch.Asset;
		V.length_mm = Patch.LengthMm;
		V.guide_front_mm = Patch.GuideFrontMm;
		V.guide_rear_mm = Patch.GuideRearMm;
		V.bogies = Patch.Bogies;
		V.axles = Patch.Axles;
	}
}

void FWbRailSim::FinishContent()
{
	if (!Building_) { return; }
	finish_content(*Building_);
	Content_ = Building_;
	Building_.reset();
	Owned_ = std::make_unique<wb::Sim>(Content_);
	Sim_ = Owned_.get();
}

void FWbRailSim::Attach(wb::Sim* Shared, wb::ContentPtr SharedContent)
{
	Owned_.reset();
	Building_.reset();
	Sim_ = Shared;
	Content_ = SharedContent;
	Pois_.clear();
	HeroTrain_ = kNoId;
	const std::shared_ptr<const wb::Snapshot> Snap = Sim_ ? Sim_->snapshot() : nullptr;
	if (Snap && !Snap->trains.empty()) { HeroTrain_ = Snap->trains.front().id; }
}

bool FWbRailSim::LoadMapText(const std::string& Text, std::string& Err)
{
	Pois_.clear();
	HeroTrain_ = kNoId;
	if (!Sim_->load_map(Text, &Err)) { return false; }
	const std::shared_ptr<const wb::Snapshot> Snap = Sim_->snapshot();
	if (Snap && !Snap->trains.empty()) { HeroTrain_ = Snap->trains.front().id; }
	return true;
}

void FWbRailSim::Step(int Ticks)
{
	const auto T0 = std::chrono::steady_clock::now();
	Sim_->step(Ticks);
	LastStepMs_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count() / (Ticks > 0 ? Ticks : 1);
}
std::shared_ptr<const wb::Snapshot> FWbRailSim::Snapshot() const { return Sim_ ? Sim_->snapshot() : nullptr; }
void FWbRailSim::DrainEvents(std::vector<wb::Event>& Out) { if (Sim_) { Sim_->drain_events(Out); } }

void FWbRailSim::BuildGeometry(const wb::Map& Map, wb::present::TrackGeometry& Out, const wb::Map* Older, const std::vector<wb::u32>* RailTiles)
{
	// perf-cpu: the whole 32 km region's smooth ground was 0.7 s at every piece of track or station placed (the stutter
	// when building); update() works out only the chunks that changed, to the same result as build()
	{ WB_SCOPE(RailTerrainUpdate); if (Older) { Terrain_.update(Map, *Older); } else { Terrain_.build(Map); } }
	wb::present::GeometryOptions Options;
	Options.straight_step_m = 2.0;
	Options.curve_step_m = 0.25;
	{ WB_SCOPE(RailTrackGeometry); wb::present::build_track_geometry(Map, &Terrain_, Options, Out, RailTiles); }
}

double FWbRailSim::GroundHeight(double X, double Y) const { return Terrain_.height(X, Y); }
double FWbRailSim::NaturalGroundHeight(double X, double Y) const { return Terrain_.natural_height(X, Y); }

void FWbRailSim::PoseTrain(const wb::Map& Map, const wb::present::TrainView& View, double Alpha, wb::present::TrainPose& Out) const
{
	wb::present::pose_train(Map, *Content_, View, Alpha, Out);
}

void FWbRailSim::PosePoint(const wb::Map& Map, const wb::present::TrainView& View, double Alpha, double BehindM, wb::present::RailSample& Out) const
{
	wb::present::pose_point(Map, View, Alpha, BehindM, Out);
}

// ---- Building worlds through the core's own commands ---------------------------------------

bool FWbRailSim::Must(const wb::Command& C, std::string& Err, wb::CmdResult* Out)
{
	const CmdResult R = Sim_->world().execute(C);
	if (Out) { *Out = R; }
	if (!R.ok())
	{
		char Buf[200];
		std::snprintf(Buf, sizeof(Buf), "%s(%d, %d, %d, %d, %d, %d) failed: %s at (%d, %d)", cmd_name(C.type), C.a[0], C.a[1], C.a[2], C.a[3], C.a[4], C.a[5], err_text(R.err), R.x, R.y);
		Err = Buf;
		return false;
	}
	return true;
}

bool FWbRailSim::Lay(FWbRailTurtle& Turtle, int Count, std::string& Err)
{
	for (int i = 0; i < Count; ++i)
	{
		TurtleStep Step;
		if (!Turtle.T.advance(Step)) { Err = "turtle: no piece ahead"; return false; }
		const Tile& Tile = Sim_->world().map.tile(Step.x, Step.y);
		if ((Tile.track & piece_bit(Step.piece)) != 0) { continue; }   // already there (joining existing track)
		if (!Must(cmd::build_track(Step.x, Step.y, piece_bit(Step.piece)), Err)) { return false; }
	}
	return true;
}

void FWbRailSim::NewWorld(int W, int H, int Level)
{
	Pois_.clear();
	HeroTrain_ = kNoId;
	Sim_->new_world(W, H, Level, 0x5741594249ull);
	Company& Co = Sim_->world().companies[0];
	Co.active = true;
	Co.unlimited = true;
	Co.name = "Hollowbrook Light Railway";
}

namespace
{
	// The roster's ids were renamed to the art's on main; the old names are still tried.
	int FindVehicle(const wb::Content& C, const char* Id)
	{
		const int Found = C.find_vehicle(Id);
		if (Found >= 0) { return Found; }
		const std::string Name(Id);
		if (Name == "tender_a") { return C.find_vehicle("tender_express_a"); }
		if (Name == "coach_a") { return C.find_vehicle("coach_bogie_a"); }
		return -1;
	}
}

// The test layout. 64 x 48 tiles, low ground at level 10, a terrace at 13 north of row 17.
//
//   y 34  +---[ tunnel under the hill ]-------------+      north straight, level 13
//         | R 7 m                            R 20 m  |
//   y 20  # viaduct (8 arches over the river)        |      west side falls 3 levels, east side climbs 3
//   ..27  #                                          |
//         |                                          |
//   y 10  |      ====siding====]                     |      row 10: bay with a buffer stop, island platform
//   y  9  |    /=====platform=====\                  |      row 9: the platform road
//   y  8  +---+--------------------+-----------------+      row 8: the through road
//        x 9  16                  37                48
bool FWbRailSim::BuildTestLayout(bool bSecondTrainRuns, std::string& Err)
{
	const int W = 64, H = 48, Low = 10, High = 13;
	NewWorld(W, H, Low);
	World& Wd = Sim_->world();
	Map& M = Wd.map;

	// ---- Land: written straight into the corners (this is a tool building a map, before the game runs).
	const auto Valley = [](int cy) {
		static const int Depth[9] = {0, 4, 8, 10, 10, 10, 8, 4, 0};   // corner lines 20..28
		return cy >= 20 && cy <= 28 ? Depth[cy - 20] : 0;
	};
	for (int cy = 0; cy <= H; ++cy)
	{
		for (int cx = 0; cx <= W; ++cx)
		{
			int Z = cy <= 14 ? Low : (cy >= 17 ? High : Low + (cy - 14));
			// The river valley across the west side; it closes in a bowl east of the line.
			const int Depth = std::max(0, Valley(cy) - 4 * std::max(0, cx - 14));
			Z -= Depth;
			// The hill over the north straight (tunnel in row 34, tiles 21..32).
			const int Dx = std::min(cx - 21, 33 - cx);
			const int DyOut = cy >= 34 && cy <= 35 ? 0 : (cy < 34 ? 34 - cy : cy - 35);
			if (Dx > 0) { Z += std::max(0, std::min(4 * Dx, 12) - 4 * DyOut); }
			// A low rise in the middle of the loop so the land is not a billiard table.
			const double Rx = (cx - 30.0) / 9.0, Ry = (cy - 22.0) / 5.0;
			const double Rise = 3.2 * std::exp(-(Rx * Rx + Ry * Ry));
			if (cy >= 18 && cy <= 30 && cx >= 18 && cx <= 44) { Z += int(std::floor(Rise + 0.5)); }
			M.set_corner(cx, cy, Z);
		}
	}
	if (!M.heights_valid()) { Err = "test layout: corner heights break the slope rule"; return false; }
	++Wd.land_revision;

	// Ground: meadow and pasture, fields in the middle, forest floor on the hill, gravel in the yard.
	bool Ok = true;
	Ok = Ok && Must(cmd::set_ground(0, 0, W - 1, H - 1, int(Ground::Grass), 0), Err);
	Ok = Ok && Must(cmd::set_ground(0, 0, W - 1, 5, int(Ground::Meadow), 0x10), Err);
	Ok = Ok && Must(cmd::set_ground(12, 12, 26, 16, int(Ground::Pasture), 0x20), Err);
	Ok = Ok && Must(cmd::set_ground(28, 12, 45, 16, int(Ground::FieldCereal), 0x31), Err);
	Ok = Ok && Must(cmd::set_ground(12, 28, 24, 31, int(Ground::FieldRapeseed), 0x40), Err);
	Ok = Ok && Must(cmd::set_ground(36, 20, 45, 31, int(Ground::FieldPloughed), 0x52), Err);
	Ok = Ok && Must(cmd::set_ground(50, 6, W - 1, 40, int(Ground::Meadow), 0x60), Err);
	Ok = Ok && Must(cmd::set_ground(20, 32, 33, 37, int(Ground::ForestFloor), 0), Err);
	Ok = Ok && Must(cmd::set_ground(18, 11, 37, 11, int(Ground::Gravel), 0), Err);
	Ok = Ok && Must(cmd::set_water(0, 23, 13, 24, 5), Err);
	if (!Ok) { return false; }

	// ---- The main loop, counter-clockwise from the west edge of tile (12, 8).
	FWbRailTurtle Tu;
	Tu.T = Turtle::at(12, 8, kEdgeW, 2);
	const int N1 = 34, N2 = 22, C1 = 5, C2 = 3, C3 = 1, C4 = 5;
	const int N3 = N1 + 3, N4 = N2 + 1;
	Ok = Ok && Lay(Tu, N1, Err);                 // south straight, row 8, tiles 12..45
	Tu.T.turn_left(); Ok = Ok && Lay(Tu, C1, Err); Tu.T.turn_left();   // generous south-east curve
	Ok = Ok && Lay(Tu, 9, Err);                  // east side, tiles (48, 11..19): climbs in 14..16
	// (tiles 20..32 follow; laid in one go)
	Ok = Ok && Lay(Tu, N2 - 9, Err);
	Tu.T.turn_left(); Ok = Ok && Lay(Tu, C2, Err); Tu.T.turn_left();   // north-east curve, 20 m
	if (!Ok) { return false; }
	// North straight, row 34, westward: tiles 46..33 on the surface, 32..21 in the tunnel, 20..10 on the surface.
	Ok = Ok && Lay(Tu, 14, Err);
	Ok = Ok && Must(cmd::build_tunnel(21, 34, 32, 34, High, kAxisEW), Err);
	for (int i = 0; i < 12; ++i) { TurtleStep S; Tu.T.advance(S); }
	Ok = Ok && Lay(Tu, N3 - 26, Err);
	Tu.T.turn_left(); Ok = Ok && Lay(Tu, C3, Err); Tu.T.turn_left();   // the tight one: 7 m
	// West side, column 9, southward: tiles 33..28 surface, 27..20 the viaduct, 19..11 surface (falls in 16..14).
	Ok = Ok && Lay(Tu, 6, Err);
	Ok = Ok && Must(cmd::build_bridge(9, 20, 9, 27, High, kAxisNS), Err);
	for (int i = 0; i < 8; ++i) { TurtleStep S; Tu.T.advance(S); }
	Ok = Ok && Lay(Tu, N4 - 14, Err);
	Tu.T.turn_left(); Ok = Ok && Lay(Tu, C4, Err); Tu.T.turn_left();   // generous south-west curve
	if (!Ok) { return false; }

	// ---- The platform road (row 9) leaves the through road at tile 16 and rejoins at tile 37.
	Tu.T = Turtle::at(15, 8, kEdgeW, 2);
	Ok = Ok && Lay(Tu, 1, Err);
	Tu.T.turn_left(); Ok = Ok && Lay(Tu, 2, Err); Tu.T.turn_right();
	Ok = Ok && Lay(Tu, 20, Err);                 // row 9, tiles 17..36
	Tu.T.turn_right(); Ok = Ok && Lay(Tu, 2, Err); Tu.T.turn_left();
	Ok = Ok && Lay(Tu, 1, Err);
	// ---- The bay (row 10) leaves the platform road at tile 19 and ends at a buffer stop in tile 36.
	Tu.T = Turtle::at(18, 9, kEdgeW, 2);
	Ok = Ok && Lay(Tu, 1, Err);
	Tu.T.turn_left(); Ok = Ok && Lay(Tu, 2, Err); Tu.T.turn_right();
	Ok = Ok && Lay(Tu, 17, Err);                 // row 10, tiles 20..36
	if (!Ok) { return false; }

	// ---- Station: an island between rows 9 and 10.
	CmdResult R;
	Ok = Ok && Must(cmd::build_station(21, 9, kAxisEW, 13, kTilePlatformB), Err, &R);
	const u32 Station = R.id;
	Ok = Ok && Must(cmd::build_station(21, 10, kAxisEW, 13, kTilePlatformA, Station), Err);
	Ok = Ok && Must(cmd::set_name(1, Station, "Hollowbrook"), Err);
	if (!Ok) { return false; }

	// ---- The express: engine, tender, four coaches and the brake coach, standing at the platform.
	const wb::Content& C = *Content_;
	Ok = Ok && Must(cmd::create_line(), Err, &R);
	const u32 Line = R.id;
	Ok = Ok && Must(cmd::line_add_stop(Line, Station, 1, 14 * kTicksPerSecond), Err);
	Ok = Ok && Must(cmd::create_train(Line), Err, &R);
	const u32 Express = R.id;
	// -railexpress=id,id,... and -railfreight=id,id,... (vehicles-engine: any consist on the review layout, so the art
	// jobs can see their stock in motion); defaults as before.
	const auto ConsistOf = [](const TCHAR* Key, std::vector<std::string> Default)
	{
		FString List;
		if (!FParse::Value(FCommandLine::Get(), Key, List, false)) { return Default; }
		TArray<FString> Ids;
		List.ParseIntoArray(Ids, TEXT(","), true);
		std::vector<std::string> Out;
		for (const FString& Id : Ids) { const FTCHARToUTF8 U(*Id.TrimStartAndEnd()); Out.emplace_back(U.Get(), size_t(U.Length())); }
		return Out.empty() ? Default : Out;
	};
	const std::vector<std::string> Consist = ConsistOf(TEXT("railexpress="), {"loco_express_a", "tender_a", "coach_a", "coach_a", "coach_a", "coach_a", "coach_brake_a"});
	for (const std::string& V : Consist)
	{
		const int Type = FindVehicle(C, V.c_str());
		if (Type < 0) { Err = std::string("no vehicle ") + V; return false; }
		Ok = Ok && Must(cmd::train_add_vehicle(Express, Type), Err);
	}
	Ok = Ok && Must(cmd::place_train(Express, 33, 9, kLayerSurface, kPieceEW, 0, 5000), Err);
	HeroTrain_ = Express;
	if (!Ok) { return false; }

	// ---- The goods: a tank engine and wagons in the bay. It only runs when asked to.
	if (FindVehicle(C, "loco_tank_a") >= 0)
	{
		u32 GoodsLine = kNoId;
		if (bSecondTrainRuns)
		{
			Ok = Ok && Must(cmd::create_line(), Err, &R);
			GoodsLine = R.id;
			Ok = Ok && Must(cmd::line_add_stop(GoodsLine, Station, 2, 60 * kTicksPerSecond), Err);
		}
		Ok = Ok && Must(cmd::create_train(GoodsLine), Err, &R);
		const u32 Goods = R.id;
		const std::vector<std::string> GoodsConsist = ConsistOf(TEXT("railfreight="), {"loco_tank_a", "wagon_coal_a", "wagon_coal_a", "wagon_coal_a", "wagon_van_a"});
		for (const std::string& V : GoodsConsist)
		{
			const int Type = FindVehicle(C, V.c_str());
			if (Type >= 0) { Ok = Ok && Must(cmd::train_add_vehicle(Goods, Type), Err); }
		}
		Ok = Ok && Must(cmd::place_train(Goods, 31, 10, kLayerSurface, kPieceEW, 0, 2000), Err);
	}
	if (!Ok) { return false; }

	Pois_ = {
		{"station", 27 * 8.0, 9.5 * 8.0, Low + 0.45, 90.0},
		{"junction", 16.5 * 8.0, 8.6 * 8.0, Low + 0.45, 90.0},
		{"junction", 37.5 * 8.0, 8.6 * 8.0, Low + 0.45, 90.0},
		{"junction", 19.5 * 8.0, 9.6 * 8.0, Low + 0.45, 90.0},
		{"siding_end", 37 * 8.0, 10.5 * 8.0, Low + 0.45, 90.0},
		{"gradient", 48.5 * 8.0, 15.5 * 8.0, Low + 1.5, 0.0},
		{"curve_generous", 47.7 * 8.0, 9.3 * 8.0, Low + 0.45, 45.0},
		{"tunnel_east", 33 * 8.0, 34.5 * 8.0, High + 0.45, 270.0},
		{"tunnel_west", 21 * 8.0, 34.5 * 8.0, High + 0.45, 270.0},
		{"curve_tight", 9.6 * 8.0, 34.2 * 8.0, High + 0.45, 225.0},
		{"viaduct", 9.5 * 8.0, 24 * 8.0, High + 0.45, 180.0},
	};
	Wd.rebuild_derived();
	Sim_->publish();
	return true;
}

// Spike 3. A field of small ovals on flat land, one train of ten vehicles on each: half of them
// a tank engine with nine wagons, half the express engine with its tender, three coaches and
// five vans. Every oval has its own platform, so every train starts, runs, brakes and dwells.
bool FWbRailSim::BuildStressLayout(int Trains, std::string& Err)
{
	const int PitchX = 18, PitchY = 6, N1 = 13, N2 = 1, Cc = 1;
	const int Cols = std::max(1, int(std::ceil(std::sqrt(double(Trains) * PitchY / PitchX))));
	const int Rows = (Trains + Cols - 1) / Cols;
	const int W = std::min(2048, Cols * PitchX + 4), H = std::min(2048, Rows * PitchY + 4);
	NewWorld(W, H, 2);
	World& Wd = Sim_->world();
	const wb::Content& C = *Content_;
	const int Tank = FindVehicle(C, "loco_tank_a"), Coal = FindVehicle(C, "wagon_coal_a"), Van = FindVehicle(C, "wagon_van_a");
	const int Loco = FindVehicle(C, "loco_express_a"), Tender = FindVehicle(C, "tender_a"), Coach = FindVehicle(C, "coach_a");
	if (Loco < 0 || Tender < 0 || Coach < 0) { Err = "stress: the express is missing from the roster"; return false; }
	bool Ok = true;
	int Made = 0;
	for (int Row = 0; Row < Rows && Made < Trains && Ok; ++Row)
	{
		for (int Col = 0; Col < Cols && Made < Trains && Ok; ++Col)
		{
			const int X0 = 2 + Col * PitchX + 1, Y0 = 2 + Row * PitchY;
			FWbRailTurtle Tu;
			Tu.T = Turtle::at(X0, Y0, kEdgeW, 2);
			for (int Side = 0; Side < 4 && Ok; ++Side)
			{
				Ok = Ok && Lay(Tu, (Side & 1) ? N2 : N1, Err);
				Tu.T.turn_left(); Ok = Ok && Lay(Tu, Cc, Err); Tu.T.turn_left();
			}
			CmdResult R;
			Ok = Ok && Must(cmd::build_station(X0, Y0, kAxisEW, N1, kTilePlatformA), Err, &R);
			const u32 Station = R.id;
			Ok = Ok && Must(cmd::create_line(), Err, &R);
			const u32 Line = R.id;
			Ok = Ok && Must(cmd::line_add_stop(Line, Station, 1, (3 + (Made * 7) % 9) * kTicksPerSecond), Err);
			Ok = Ok && Must(cmd::create_train(Line), Err, &R);
			const u32 Train = R.id;
			const bool bExpress = (Made & 1) != 0 || Tank < 0 || Coal < 0 || Van < 0;
			if (bExpress)
			{
				Ok = Ok && Must(cmd::train_add_vehicle(Train, Loco), Err) && Must(cmd::train_add_vehicle(Train, Tender), Err);
				for (int i = 0; i < 3; ++i) { Ok = Ok && Must(cmd::train_add_vehicle(Train, Coach), Err); }
				for (int i = 0; i < 5; ++i) { Ok = Ok && Must(cmd::train_add_vehicle(Train, Van >= 0 ? Van : Coach), Err); }
			}
			else
			{
				Ok = Ok && Must(cmd::train_add_vehicle(Train, Tank), Err);
				for (int i = 0; i < 9; ++i) { Ok = Ok && Must(cmd::train_add_vehicle(Train, (i % 3) == 2 ? Van : Coal), Err); }
			}
			Ok = Ok && Must(cmd::place_train(Train, X0 + N1 - 1, Y0, kLayerSurface, kPieceEW, 0, 6000), Err);
			if (Made == 0) { HeroTrain_ = Train; }
			++Made;
		}
	}
	if (!Ok) { return false; }
	Wd.rebuild_derived();
	Sim_->publish();
	return true;
}

// ---- Building ---------------------------------------------------------------------------------

wb::tool::Node FWbRailSim::NearestNode(int XMm, int YMm) const { return wb::tool::nearest_node(XMm, YMm); }

wb::Command FWbRailSim::DragTrack(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, const wb::tool::DragOptions& Options, wb::tool::Node* Reached) const
{
	return wb::tool::drag_track(Map, *Content_, From, To, Options, Reached);
}

wb::Command FWbRailSim::DragRemove(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, const wb::tool::DragOptions& Options) const
{
	return wb::tool::drag_remove(Map, From, To, Options);
}

wb::Command FWbRailSim::RailAlong(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, wb::u8 Kind) const { return wb::tool::rail_along(Map, From, To, Kind); }   // rail (the decades)
void FWbRailSim::BuildTrackGeometry(const wb::Map& Map, wb::present::TrackGeometry& Out, const std::vector<wb::u32>* RailTiles) const
{
	wb::present::GeometryOptions Options;   // as BuildGeometry's
	Options.straight_step_m = 2.0;
	Options.curve_step_m = 0.25;
	wb::present::build_track_geometry(Map, &Terrain_, Options, Out, RailTiles);
}

bool FWbRailSim::RefreshTerrainChunk(const wb::Map& Map, wb::i32 CX, wb::i32 CY) { return Terrain_.refresh_chunk(Map, CX, CY); }   // perf-cpu
bool FWbRailSim::ChunkUnchanged(const wb::Map& Now, const wb::Map& Older, wb::i32 CX, wb::i32 CY) { return Now.chunk_unchanged(Older, CX, CY); }   // rail (chunks)
void FWbRailSim::RoadTraffic(const wb::Snapshot& Snapshot, std::vector<wb::u16>& PerTile) { wb::present::road_traffic(Snapshot, PerTile); }   // rail (the decades)
wb::i32 FWbRailSim::MotorSharePermille(wb::i32 Year) { return wb::present::motor_share_permille(Year); }   // rail (the decades)
bool FWbRailSim::CurveLine(const wb::Map& Map, const wb::TrackCurve& Curve, double StepM, std::vector<wb::present::Vec2>& Out) { return wb::present::curve_line(Map, Curve, StepM, Out); }   // rail (the decades)
// >>> modes (engine C, night 3)
#ifdef WB_HAVE_SHIP_POSE
void FWbRailSim::PoseShip(const wb::Map& Map, const wb::Content& Content, const wb::present::ShipView& View, double Alpha, wb::present::ShipPose& Out) { wb::present::pose_ship(Map, Content, View, Alpha, Out); }
void FWbRailSim::PoseLock(const wb::present::LockView& View, double Alpha, wb::present::LockPose& Out) { wb::present::pose_lock(View, Alpha, Out); }
#endif
#ifdef WB_HAVE_AIR_POSE
void FWbRailSim::PoseAircraft(const wb::present::AircraftView& View, double Alpha, wb::present::AircraftPose& Out) { wb::present::pose_aircraft(View, Alpha, Out); }
void FWbRailSim::AirportDraw(const wb::Content& Content, const wb::present::AirportView& View, wb::present::AirportDraw& Out) { wb::present::airport_draw(Content, View, Out); }
#endif
#ifdef WB_HAVE_ROAD_POSE
#ifdef WB_HAVE_ROAD_GEOM
// roads-engine
void FWbRailSim::BuildRoadGeometry(const wb::Map& Map, wb::i32 X0, wb::i32 Y0, wb::i32 X1, wb::i32 Y1, wb::present::RoadGeometry& Out, double StepM) { wb::present::build_road_geometry(Map, nullptr, X0, Y0, X1, Y1, Out, StepM); }
void FWbRailSim::RoadLaneAt(const wb::Map& Map, const wb::RoadStep& Step, double AlongMm, double LaneM, wb::present::RoadLanePoint& Out) { wb::present::road_lane_at(Map, nullptr, Step, AlongMm, LaneM, Out); }
void FWbRailSim::RoadNextSteps(const wb::Map& Map, const wb::RoadStep& From, wb::present::RoadStepList& Out) { wb::present::road_next_steps(Map, From, Out); }
void FWbRailSim::RoadFillStep(const wb::Map& Map, const wb::RoadStep* Prev, wb::RoadStep& Step, const wb::RoadStep* Next, wb::i32 LaneMm) { wb::road_fill_step(Map, Prev, Step, Next, LaneMm); }
bool FWbRailSim::RoadMovementsConflict(wb::u16 Road, wb::u8 EntryA, wb::u8 ExitA, wb::u8 EntryB, wb::u8 ExitB) { return wb::road_movements_conflict(Road, EntryA, ExitA, EntryB, ExitB); }
double FWbRailSim::RoadLaneOffsetM(wb::u8 Surface, wb::u8 Cls, wb::i32 Year) { return wb::present::road_lane_offset_m(Surface, Cls, Year); }
wb::i32 FWbRailSim::RoadJunctionKind(const wb::Map& Map, wb::i32 X, wb::i32 Y) { return static_cast<wb::i32>(wb::road_junction_kind(Map, X, Y)); }   // night5 roads tool
double FWbRailSim::RoadRoundaboutLenM(const wb::Map& Map, const wb::RoadStep& Step, double LaneM) { return wb::present::road_roundabout_len_m(Map, Step, LaneM); }
#endif
void FWbRailSim::PoseRoadVehicle(const wb::Map& Map, const wb::Content& Content, const wb::present::RoadVehicleView& View, double Alpha, wb::present::RoadVehiclePose& Out) { wb::present::pose_road_vehicle(Map, Content, View, Alpha, Out); }
void FWbRailSim::RoadPlace(const wb::Map& Map, const wb::present::RoadVehicleView& View, double Alpha, double BehindM, wb::present::RoadPlace& Out) { wb::present::road_place(Map, View, Alpha, BehindM, Out); }
#endif
// <<< modes

wb::Command FWbRailSim::Platform(const wb::Map& Map, int X, int Y, wb::Axis Axis, int Length, wb::u32 Station) const
{
	// rail (the decades): along an elevated guideway the platform goes up on it, at its level (docs/core/api.md 17.8:
	// build_platform on kLayerGuide); tool::platform lays ground platforms only. The run's middle tile gives the level.
	const int N = std::max(Length, 1);
	int OnGuide = 0;
	for (int I = 0; I < N; ++I)
	{
		const int TX = Axis == wb::kAxisNS ? X : X + I, TY = Axis == wb::kAxisNS ? Y + I : Y;
		OnGuide += Map.has_tile(TX, TY) && Map.tile(TX, TY).guide != 0 ? 1 : 0;
	}
	if (OnGuide * 2 > N)
	{
		const int MX = Axis == wb::kAxisNS ? X : X + N / 2, MY = Axis == wb::kAxisNS ? Y + N / 2 : Y;
		int Level = Map.has_tile(MX, MY) && Map.tile(MX, MY).guide != 0 ? Map.tile(MX, MY).guide_level : -1;
		for (int I = 0; I < N && Level < 0; ++I)
		{
			const int TX = Axis == wb::kAxisNS ? X : X + I, TY = Axis == wb::kAxisNS ? Y + I : Y;
			if (Map.has_tile(TX, TY) && Map.tile(TX, TY).guide != 0) { Level = Map.tile(TX, TY).guide_level; }
		}
		return wb::cmd::build_platform(X, Y, Axis, Length, Level, Station, wb::kLayerGuide);
	}
	return wb::tool::platform(Map, X, Y, Axis, Length, Station);
}

wb::Command FWbRailSim::Depot(const wb::Map& Map, int X, int Y, wb::Edge Entry) const { return wb::tool::depot(Map, X, Y, Entry); }

wb::Command FWbRailSim::DragRoad(const wb::Map& Map, int AX, int AY, int BX, int BY, bool bBendLate, int Cls, bool bRoute) const
{
	wb::tool::RoadDragOptions O;
	O.bend_late = bBendLate;
	O.cls = Cls;
	O.route = bRoute;   // core 1: round houses and water, rivers bridged, track crossed square (else the one-corner shape)
	return wb::tool::drag_road(Map, AX, AY, BX, BY, O);
}

wb::Command FWbRailSim::DragJoin(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, const wb::tool::DragOptions& Options, wb::tool::Node* End) const
{
	return Content_ ? wb::tool::drag_join(Map, *Content_, From, To, Options, End) : wb::Command();
}

wb::Command FWbRailSim::PassingLoop(const wb::Map& Map, wb::PieceRef A, wb::PieceRef B, bool bLeft, const wb::tool::DragOptions& Options, std::string* Why) const
{
	return Content_ ? wb::tool::passing_loop(Map, *Content_, A, B, bLeft, Options, Why) : wb::Command();
}

wb::Command FWbRailSim::ParallelTrack(const wb::Map& Map, wb::PieceRef A, wb::PieceRef B, bool bLeft, const wb::tool::DragOptions& Options, std::string* Why) const
{
	return Content_ ? wb::tool::parallel_track(Map, *Content_, A, B, bLeft, Options, Why) : wb::Command();
}

std::vector<wb::u32> FWbRailSim::StationsAlong(const wb::Map& Map, int X, int Y) const
{
	return wb::tool::stations_along(Map, X, Y);
}

wb::tool::DepotPick FWbRailSim::DepotFacing(const wb::Map& Map, int X, int Y, wb::Edge PointerEdge) const
{
	return Content_ ? wb::tool::depot_facing(Map, *Content_, X, Y, PointerEdge, wb::tool::DragOptions()) : wb::tool::DepotPick();
}

wb::tool::SignalPick FWbRailSim::SignalAt(const wb::Map& Map, int XMm, int YMm, bool bBoth) const
{
	return wb::tool::signal_at(Map, XMm, YMm, bBoth);
}

wb::Command FWbRailSim::SignalsBetween(const wb::Map& Map, const wb::tool::SignalPick& From, const wb::tool::SignalPick& To, int Spacing, bool bBoth) const
{
	return wb::tool::signals_between(Map, From, To, Spacing, bBoth);
}

wb::Command FWbRailSim::PlatformFor(const wb::Map& Map, int X, int Y, wb::Axis Axis, int LongestTrainMm) const
{
	return wb::tool::platform_for(Map, X, Y, Axis, LongestTrainMm);
}

wb::Command FWbRailSim::RouteTrack(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, const wb::tool::DragOptions& Options, wb::tool::Node* Reached) const
{
	return Content_ ? wb::tool::route_track(Map, *Content_, From, To, Options, Reached) : wb::Command();
}

wb::Command FWbRailSim::DragRoadNodes(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, bool bBendLate, int Cls, wb::tool::Node* Reached) const
{
	wb::tool::RoadDragOptions O;
	O.bend_late = bBendLate;
	O.cls = Cls;
	O.curve_radius_m = 0;   // the widest curve that fits the bend
	return wb::tool::drag_road(Map, From, To, O, Reached);
}

wb::Command FWbRailSim::RoadStop(const wb::Map& Map, int X, int Y, bool bLorry, int XMm, int YMm) const
{
	return wb::tool::road_stop(Map, X, Y, bLorry, XMm, YMm, -1);
}

wb::Command FWbRailSim::RoadDepot(const wb::Map& Map, int X, int Y, int XMm, int YMm) const
{
	return wb::tool::road_depot(Map, X, Y, XMm, YMm);
}

wb::Command FWbRailSim::DragRoadRemove(const wb::Map& Map, int AX, int AY, int BX, int BY) const
{
	return wb::tool::drag_road_remove(Map, AX, AY, BX, BY);
}

wb::Command FWbRailSim::DragCanal(const wb::Map& Map, int X0, int Y0, int X1, int Y1, bool bBendLate) const
{
	// Core 4's waterway (api.md 22.2): it follows the land and puts its own three-tile locks in where it climbs or falls.
	return wb::tool::drag_waterway(Map, *Content_, X0, Y0, X1, Y1, bBendLate);
}

wb::Command FWbRailSim::SuggestLock(const wb::Map& Map, int X, int Y) const
{
	return wb::tool::suggest_lock(Map, X, Y);
}

wb::Plan FWbRailSim::Plan(const wb::Command& C) const { return Sim_ ? Sim_->plan(C) : wb::Plan(); }

void FWbRailSim::Submit(const wb::Command& C)
{
	if (Sim_) { Sim_->submit(C); }
}

const char* FWbRailSim::ErrText(wb::Err E) const { return wb::err_text(E); }
std::string FWbRailSim::WhyProblem(const wb::PlanProblem& Problem) { return wb::why_problem(Problem); }

bool FWbRailSim::CommandByName(const std::string& Name, wb::CmdType& Out) const { return wb::cmd_from_name(Name, Out); }
wb::Command FWbRailSim::TurnTrain(wb::u32 Train) { return wb::cmd::turn_train(Train); }

wb::Command FWbRailSim::LayTrack(const std::vector<wb::TrackItem>& Items) const { return wb::cmd::lay_track(Items); }
wb::Command FWbRailSim::LiftTrack(const std::vector<wb::TrackItem>& Items) const { return wb::cmd::lift_track(Items); }
void FWbRailSim::TrackItemsOf(const wb::Command& C, std::vector<wb::TrackItem>& Out) const { wb::track_items_of(C, Out); }

// ---- Path signals ---------------------------------------------------------------------------

wb::Command FWbRailSim::SignalsAlong(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, int Spacing, bool bBoth) const
{
	return wb::tool::signals_along(Map, From, To, Spacing, bBoth);
}

wb::Command FWbRailSim::SetSignals(const std::vector<wb::SignalItem>& Items) const { return wb::cmd::set_signals(Items); }
void FWbRailSim::SignalItemsOf(const wb::Command& C, std::vector<wb::SignalItem>& Out) const { wb::signal_items_of(C, Out); }
int FWbRailSim::StandingRoomMm(const wb::Map& Map, wb::PieceRef At) const { return wb::tool::standing_room_mm(Map, At); }

int FWbRailSim::Signalling() const
{
	// Set when the map is loaded (or by a map maker's SetRules) and read here for presentation only.
	return Sim_ ? int(Sim_->world().signalling) : 0;
}

void FWbRailSim::RouteLine(const wb::Map& Map, const wb::PathStep* Steps, size_t Count, double FromM, double StepM, std::vector<wb::present::RailSample>& Out) const
{
	Out.clear();
	if (Count == 0 || StepM <= 0.0) { return; }
	wb::present::RouteCurve Curve;
	Curve.build(Map, Steps, Count);
	const double End = Curve.logical_start(Count - 1) + Curve.base_len(Count - 1);
	wb::present::RailSample Sample;
	for (double S = FromM; S < End; S += StepM)
	{
		Curve.eval(S, Sample);
		Out.push_back(Sample);
	}
	Curve.eval(End, Sample);
	Out.push_back(Sample);
}
