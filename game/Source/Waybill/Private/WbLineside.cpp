#include "WbLineside.h"
#include "WbRailSim.h"
#include "WbProfile.h"
#include "WbAssets.h"
#include "WbWeather.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "WbTune.h"

#include "wb/track.h"
#include "wb/world.h"

namespace
{
	const FVector Up(0, 0, 1);
	const FName SignalPost(TEXT("prop_rail_signal_semaphore_a")), SignalArm(TEXT("prop_rail_signal_semaphore_a_arm"));

	/** A frame whose asset +X points along Side (platform modules: "the platform is on +X"). */
	FWbRailFrame SideFrame(const FVector& Origin, const FVector& Side)
	{
		return FWbRailFrame::Along(Origin, FVector::CrossProduct(Up, Side), Up);
	}
}

void FWbLineside::Add(FName Mesh, const FWbRailFrame& Frame, bool bMirror, uint16 Station, bool bStands, float GroundAbove)
{
	if (Skip.Contains(Mesh)) { return; }
	Batches.FindOrAdd(Mesh).Add(Frame.ToUE(FVector::ZeroVector, bMirror));
	BatchGround.FindOrAdd(Mesh).Add(GroundAbove);
	Fit.Add(Mesh, Frame, Station, bStands);
}

bool FWbLineside::AddIfItFits(FName Mesh, const FWbRailFrame& Frame, const FWbSite& Site)
{
	if (Skip.Contains(Mesh)) { return false; }
	if (Fit.Fouls(Mesh, Frame) || Site.IsWet(Frame.O.X, Frame.O.Y) || Fit.InsideAny(Frame.O + FVector(0, 0, 0.5), TEXT("platform_"))) { return false; }
	Add(Mesh, Frame, false, 0, true);
	return true;
}

bool FWbLineside::AddSignal(const FVector& TrackPoint, const FVector& TravelDir, const FWbSite& Site)
{
	if (Skip.Contains(SignalPost)) { return false; }
	// 3.2 m left of its track, its front toward the approaching train.
	FWbRailFrame F = FWbRailFrame::Along(TrackPoint, TravelDir, Up);
	F.O = TrackPoint - F.X * 3.2;
	if (Fit.Fouls(SignalPost, F) || Site.IsWet(F.O.X, F.O.Y) || Fit.InsideAny(F.O + FVector(0, 0, 0.5), TEXT("platform_"))) { return false; }
	FSignal S;
	S.Frame = F;
	S.Dir = TravelDir.GetSafeNormal();
	const FWbRailAssetDef& Def = WbRail::Asset(SignalPost);
	for (const FWbRailPartDef& P : Def.Parts)
	{
		if (P.Kind == EWbRailPart::Rotor) { S.ArmAt = P.At; S.ClearDeg = P.ActiveDeg; S.Angle = P.RestDeg; }
	}
	Signals.Add(S);
	Add(SignalPost, F, false, 0, true);
	return true;
}

bool FWbLineside::AddPathSignal(const FVector& TrackPoint, const FVector& TravelDir, uint32 Ref, const FWbSite& Site)
{
	// On the left of its track, facing the train it governs; on the right where the left is taken (water, a
	// platform, another track's gauge); and on the left all the same when neither side is free: it must be seen.
	FWbRailFrame F = FWbRailFrame::Along(TrackPoint, TravelDir, Up);
	const FVector Left = TrackPoint - F.X * 3.2, Right = TrackPoint + F.X * 3.2;
	const auto Free = [&](const FVector& At)
	{
		FWbRailFrame Try = F;
		Try.O = At;
		return !(Fit.Fouls(SignalPost, Try) || Site.IsWet(At.X, At.Y) || Fit.InsideAny(At + FVector(0, 0, 0.5), TEXT("platform_")));
	};
	F.O = Free(Left) || !Free(Right) ? Left : Right;
	FSignal S;
	S.Frame = F;
	S.Dir = TravelDir.GetSafeNormal();
	S.Ref = Ref;
	const FWbRailAssetDef& Def = WbRail::Asset(SignalPost);
	for (const FWbRailPartDef& P : Def.Parts)
	{
		if (P.Kind == EWbRailPart::Rotor) { S.ArmAt = P.At; S.ClearDeg = P.ActiveDeg; S.Angle = P.RestDeg; }
	}
	if (const FVector2D* Was = ArmWas.Find(Ref)) { S.Angle = Was->X; S.Rate = Was->Y; }
	Signals.Add(S);
	// Not through Add(): a map that places signal posts of its own must not keep the simulation's from being drawn.
	Batches.FindOrAdd(SignalPost).Add(F.ToUE(FVector::ZeroVector, false));
	BatchGround.FindOrAdd(SignalPost).Add(-1000.0f);
	Fit.Add(SignalPost, F, 0, true);
	return true;
}

void FWbLineside::SetClearSignals(const std::vector<wb::PieceRef>& Clear)
{
	ClearNow.Reset();
	for (const wb::PieceRef Ref : Clear) { ClearNow.Add(uint32(Ref)); }
}

void FWbLineside::RefreshTiles(const wb::Map& Map, const wb::Map* Older)
{
	const int32 CX = Map.chunks_x(), CY = Map.chunks_y();
	const bool bAll = !Older || Map.width() != TilesW || Map.height() != TilesH || ChunkTiles.Num() != CX * CY || Older->width() != Map.width() || Older->height() != Map.height();
	TilesW = Map.width(); TilesH = Map.height();
	if (bAll) { ChunkTiles.Reset(); ChunkTiles.SetNum(CX * CY); }
	bool bAny = bAll;
	for (int32 Cy = 0; Cy < CY; ++Cy)
	{
		for (int32 Cx = 0; Cx < CX; ++Cx)
		{
			if (!bAll && FWbRailSim::ChunkUnchanged(Map, *Older, Cx, Cy)) { continue; }
			bAny = true;
			TArray<FIntPoint>& List = ChunkTiles[Cy * CX + Cx];
			List.Reset();
			const int32 X0 = Cx * wb::kMapChunk, Y0 = Cy * wb::kMapChunk;
			const int32 X1 = FMath::Min(TilesW, X0 + wb::kMapChunk), Y1 = FMath::Min(TilesH, Y0 + wb::kMapChunk);
			for (int32 Y = Y0; Y < Y1; ++Y)
			{
				for (int32 X = X0; X < X1; ++X)
				{
					const wb::Tile& T = Map.tile(X, Y);
					if (T.track != 0 || T.station != 0 || T.signals != 0 || T.depot != 0 || (T.flags & wb::kTileRoadDeck) != 0
						|| T.bridge != wb::kAxisNone || T.tunnel != wb::kAxisNone || T.guide != 0) { List.Add(FIntPoint(X, Y)); }   // (and what the track's geometry looks at)
				}
			}
		}
	}
	if (!bAny) { return; }
	Interesting.Reset();
	for (const TArray<FIntPoint>& List : ChunkTiles) { Interesting.Append(List); }
	Interesting.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.Y != B.Y ? A.Y < B.Y : A.X < B.X; });   // the passes' own order: west to east, south to north
}

void FWbLineside::Build(AActor* Owner, const wb::Map& Map, const wb::present::TrackGeometry& Geometry, const FWbRailTrack& Track, const TSet<FName>& Placed, const FWbSite& Site, const wb::Map* Older)
{
	RefreshTiles(Map, Older);
	// perf-cpu: each part's time, logged when a rebuild takes over 10 ms
	double LsAt = FPlatformTime::Seconds(), LsTotal = 0.0;
	FString LsLog;
	const auto LsStage = [&LsAt, &LsTotal, &LsLog](const TCHAR* Part) { const double Now = FPlatformTime::Seconds(); const double Ms = (Now - LsAt) * 1000.0; LsTotal += Ms; LsLog += FString::Printf(TEXT(" %s %.1f"), Part, Ms); LsAt = Now; };
	const auto Ground = [&Site](double X, double Y) { return Site.GroundAt(X, Y); };
	{ WB_SCOPE(LinesideFit); Fit.Begin(Map, Geometry); }
	Skip = Placed;
	// A lever placed by the map brings its arm with it.
	if (Skip.Contains(TEXT("prop_rail_point_lever"))) { Skip.Add(TEXT("prop_rail_point_lever_arm")); }
	for (const TWeakObjectPtr<UInstancedStaticMeshComponent>& C : Components) { if (C.IsValid()) { C->DestroyComponent(); } }
	Components.Reset();
	Batches.Reset();
	BatchGround.Reset();
	// A path signal's arm stays where it is when the railway is drawn again (a piece of track laid elsewhere).
	ArmWas.Reset();
	for (const FSignal& S : Signals) { if (S.Ref != 0xFFFFFFFFu) { ArmWas.Add(S.Ref, FVector2D(S.Angle, S.Rate)); } }
	Signals.Reset();
	Stats = FStats();
	// The level track stands at on a tile: its formation's when it has one (track a player laid stands on a
	// formation that need not be the land's level), else the land's.
	const auto TrackLevel = [&Map](int32 X, int32 Y) { const wb::Tile& T = Map.tile(X, Y); return T.formation != wb::kFormNone ? wb::formation_base_mm(T.formation, T.formation_level) / 1000.0 : double(Map.corner(X, Y)); };

	LsStage(TEXT("fit and tiles"));
	// ---- Platforms: a module per platform tile, a canopy along an island.
	// Everything a station draws stays on the station's own tiles: the ramp down at each end of a platform is
	// the platform's last tile, never the tile beyond it (which may hold a curve or a turnout today, and
	// whatever the player builds there tomorrow).
	const auto PlatformSide = [&](int32 X, int32 Y, uint8 Flag, uint16 Station, FVector& OutSide, FVector& OutAlong) -> bool
	{
		if (!Map.has_tile(X, Y)) { return false; }
		const wb::Tile& Tile = Map.tile(X, Y);
		if (Tile.station == 0 || (Station != 0 && Tile.station != Station) || (Tile.flags & Flag) == 0) { return false; }
		const bool bNS = (Tile.track & wb::piece_bit(wb::kPieceNS)) != 0;
		// A is the west side of a north-south track, the south side of an east-west one.
		OutSide = bNS ? FVector(-1, 0, 0) : FVector(0, -1, 0);
		if (Flag == wb::kTilePlatformB) { OutSide = -OutSide; }
		OutAlong = bNS ? FVector(0, 1, 0) : FVector(1, 0, 0);
		return true;
	};
	for (const FIntPoint& XY : Interesting)
	{
		const int32 X = XY.X, Y = XY.Y;
		{
			for (const uint8 Flag : { wb::kTilePlatformA, wb::kTilePlatformB })
			{
				FVector Side, Along;
				if (!PlatformSide(X, Y, Flag, 0, Side, Along)) { continue; }
				const uint16 Station = Map.tile(X, Y).station;
				const FVector Centre((X + 0.5) * 8.0, (Y + 0.5) * 8.0, TrackLevel(X, Y));
				// An island: the next track over has a platform facing this one.
				const int32 Nx = X + FMath::RoundToInt32(Side.X), Ny = Y + FMath::RoundToInt32(Side.Y);
				FVector S2, A2;
				const uint8 Facing = Flag == wb::kTilePlatformA ? wb::kTilePlatformB : wb::kTilePlatformA;
				const bool bIsland = PlatformSide(Nx, Ny, Facing, Station, S2, A2);
				// A building behind the platform brings its own apron to the platform's back edge: no fence there.
				const bool bBuildingBehind = !bIsland && Map.has_tile(Nx, Ny) && Map.tile(Nx, Ny).track == 0 && (Map.tile(Nx, Ny).flags & wb::kTileBlocked) != 0;
				const bool bPlain = bIsland || bBuildingBehind;
				const FWbRailFrame F = SideFrame(Centre, Side);
				// Which ends of the platform this tile is: the frame's +Y end, its -Y end, both (a platform one tile long) or neither.
				const bool bEndFwd = !PlatformSide(X + FMath::RoundToInt32(F.Y.X), Y + FMath::RoundToInt32(F.Y.Y), Flag, Station, S2, A2);
				const bool bEndBack = !PlatformSide(X - FMath::RoundToInt32(F.Y.X), Y - FMath::RoundToInt32(F.Y.Y), Flag, Station, S2, A2);
				FName Module = bPlain ? FName(TEXT("platform_side_plain_8m")) : FName(TEXT("platform_side_8m"));
				if (WbSite::Before())
				{
					// As the first build had it: a fenced module on every tile and the ramps on the tiles beyond.
					Add(bIsland ? FName(TEXT("platform_side_plain_8m")) : FName(TEXT("platform_side_8m")), F, false, Station);
					for (const int32 Step : { 1, -1 })
					{
						const int32 Ex = X + FMath::RoundToInt32(F.Y.X) * Step, Ey = Y + FMath::RoundToInt32(F.Y.Y) * Step;
						if (PlatformSide(Ex, Ey, Flag, Station, S2, A2) || !Map.has_tile(Ex, Ey)) { continue; }
						const FVector C2((Ex + 0.5) * 8.0, (Ey + 0.5) * 8.0, Centre.Z);
						Add(Step > 0 ? FName(TEXT("platform_ramp_8m")) : FName(TEXT("platform_ramp_8m_m")), SideFrame(C2, Side), false, Station);
					}
					continue;
				}
				if (bEndFwd != bEndBack)
				{
					// The ramp is level with the platform at one end of its tile and on the ground 0.4 m short of the other.
					Module = bEndFwd ? (bPlain ? FName(TEXT("platform_ramp_plain_8m")) : FName(TEXT("platform_ramp_8m")))
						: (bPlain ? FName(TEXT("platform_ramp_plain_8m_m")) : FName(TEXT("platform_ramp_8m_m")));
				}
				Add(Module, F, false, Station);
				// The canopy stands on the island's centre line (the tile edge between the two tracks); placed once, from the B side.
				if (bIsland && Flag == wb::kTilePlatformB)
				{
					int32 Before = 0, After = 0;
					while (PlatformSide(X - FMath::RoundToInt32(Along.X) * (Before + 1), Y - FMath::RoundToInt32(Along.Y) * (Before + 1), Flag, Station, S2, A2)) { ++Before; }
					while (PlatformSide(X + FMath::RoundToInt32(Along.X) * (After + 1), Y + FMath::RoundToInt32(Along.Y) * (After + 1), Flag, Station, S2, A2)) { ++After; }
					const int32 Keep = FMath::RoundToInt32(FWbTune::Get().F(TEXT("rail.canopy_margin_tiles"), 3.0f));
					if (Before >= Keep && After >= Keep)
					{
						const FWbRailFrame Cf = FWbRailFrame::Along(Centre + Side * 4.0, Along, Up);
						Add(TEXT("platform_canopy_8m"), Cf, false, Station);
						// The gable ends close the run at the outer edge of its last module (level tiles on both sides of it).
						if (Before == Keep) { Add(TEXT("platform_canopy_end"), Cf.Child(FVector(0, -4, 0)), false, Station); }
						if (After == Keep) { Add(TEXT("platform_canopy_end"), FWbRailFrame::Along(Cf.Point(FVector(0, 4, 0)), -Along, Up), false, Station); }
					}
				}
			}
		}
	}

	LsStage(TEXT("platforms"));
	// ---- Signals at the ends of every platform road that runs on, one for each direction of departure.
	for (const FIntPoint& XY : Interesting)
	{
		const int32 X = XY.X, Y = XY.Y;
		{
			const wb::Tile& Tile = Map.tile(X, Y);
			if (bPathSignals || Tile.station == 0 || Tile.track == 0) { continue; }   // with path signals none stands for show
			const bool bNS = (Tile.track & wb::piece_bit(wb::kPieceNS)) != 0;
			const int32 Dx = bNS ? 0 : 1, Dy = bNS ? 1 : 0;
			for (const int32 Step : { 1, -1 })
			{
				const int32 Ex = X + Dx * Step, Ey = Y + Dy * Step;
				if (Map.has_tile(Ex, Ey) && Map.tile(Ex, Ey).station != 0) { continue; }   // not the end of the run
				bool bRunsOn = true;
				for (int32 k = 1; k <= 4; ++k)
				{
					const int32 Tx = X + Dx * Step * k, Ty = Y + Dy * Step * k;
					bRunsOn = bRunsOn && Map.has_tile(Tx, Ty) && Map.tile(Tx, Ty).track != 0;
				}
				if (!bRunsOn) { continue; }
				// The starter stands at the very end of the station's last tile (beside the foot of the platform
				// ramp), not out on the next tile.
				const FVector Dir(Dx * Step, Dy * Step, 0);
				AddSignal(FVector((X + 0.5) * 8.0, (Y + 0.5) * 8.0, TrackLevel(X, Y)) + Dir * 3.92, Dir, Site);
			}
		}
	}

	LsStage(TEXT("platform signals"));
	// ---- Path signals: one at the exit node of every signalled directed piece (not in a tunnel's bore).
	if (bPathSignals)
	{
		for (const FIntPoint& XY : Interesting)
		{
			const int32 X = XY.X, Y = XY.Y;
			{
				const wb::Tile& Tile = Map.tile(X, Y);
				if (Tile.signals == 0) { continue; }
				for (int32 Slot = 0; Slot < 7; ++Slot)
				{
					for (uint32 Dir = 0; Dir < 2; ++Dir)
					{
						if ((Tile.signals & (1u << (Slot * 2 + int32(Dir)))) == 0) { continue; }
						const wb::Layer Layer = Slot < 6 ? wb::kLayerSurface : wb::kLayerBridge;
						const wb::Piece Piece = Slot < 6 ? wb::Piece(Slot) : wb::axis_piece(Tile.bridge);
						const wb::Edge EA = wb::kPieceEndA[Piece], EB = wb::kPieceEndB[Piece];
						const wb::Edge From = Dir ? EB : EA, To = Dir ? EA : EB;
						const double Z = Layer == wb::kLayerBridge ? double(Tile.bridge_level)
							: Tile.formation != wb::kFormNone ? wb::formation_edge_mm(Tile.formation, Tile.formation_level, To) / 1000.0 : Site.GroundAt(X * 8.0 + wb::kEdgeHx[To] * 4.0, Y * 8.0 + wb::kEdgeHy[To] * 4.0);
						const FVector A(X * 8.0 + wb::kEdgeHx[From] * 4.0, Y * 8.0 + wb::kEdgeHy[From] * 4.0, Z), B(X * 8.0 + wb::kEdgeHx[To] * 4.0, Y * 8.0 + wb::kEdgeHy[To] * 4.0, Z);
						// A metre and a half short of the node: where the train that it holds stops.
						const FVector Travel = (B - A).GetSafeNormal();
						AddPathSignal(B - Travel * 1.5, Travel, uint32(wb::make_ref(Map.tile_index(X, Y), Layer, Piece, Dir)), Site);
					}
				}
			}
		}
	}

	LsStage(TEXT("path signals"));
	// ---- The bridge under every bridge run, chosen by its clearance; portals at both mouths of every tunnel.
	for (const wb::present::StructureRun& Run : Geometry.structures)
	{
		const bool bEW = Run.axis == wb::kAxisEW;
		const FVector Along = bEW ? FVector(1, 0, 0) : FVector(0, 1, 0);
		const FVector Start = bEW ? FVector(Run.x * 8.0, (Run.y + 0.5) * 8.0, double(Run.level)) : FVector((Run.x + 0.5) * 8.0, Run.y * 8.0, double(Run.level));
		const double Length = Run.tiles * 8.0;
		if (Run.layer == wb::kLayerBridge)
		{
			const FWbBridgePlan Plan = WbBridge::Plan(Run, Site);
			// Each piece is told where the water or the ground under it is (its origin is at the deck, or at its own
			// top): its damp foot, the wet band and the green begin there, not 14 m down at its buried foot.
			for (const FWbBridgePlan::FPiece& Piece : Plan.Pieces)
			{
				// (2000 more: the line is water, as WbWeather::Write marks it.)
				const float Line = float(Site.SurfaceAt(Piece.Frame.O.X, Piece.Frame.O.Y) - Piece.Frame.O.Z);
				Add(Piece.Id, Piece.Frame, false, 0, false, Site.IsWet(Piece.Frame.O.X, Piece.Frame.O.Y) ? Line + 2000.0f : Line);
			}
			for (const FString& Problem : Plan.Problems) { Fit.AddProblem(Problem); }
			if (!bPlansLogged) { UE_LOG(LogWb, Display, TEXT("LogWb: sitefit: %s"), *Plan.Summary); }   // perf-cpu: (the first build only: every bridge at every change before)
		}
		else if (Run.layer == wb::kLayerTunnel)
		{
			// The portal's open air is its -Y, the hill its +Y.
			const FWbRailFrame A = FWbRailFrame::Along(Start + Along * PortalInset(Run.portal_a_m), Along, Up);
			const FWbRailFrame B = FWbRailFrame::Along(Start + Along * (Length - PortalInset(Run.portal_b_m)), -Along, Up);
			Add(TEXT("tunnel_portal_a"), A);
			Add(TEXT("tunnel_portal_a"), B);
			const FString Where = FString::Printf(TEXT("tunnel at tile (%d, %d), %d tiles %s"), Run.x, Run.y, Run.tiles, bEW ? TEXT("east") : TEXT("north"));
			Fit.AddPortal(A, Where + (bEW ? TEXT(", west mouth") : TEXT(", south mouth")));
			Fit.AddPortal(B, Where + (bEW ? TEXT(", east mouth") : TEXT(", north mouth")));
		}
	}

	LsStage(TEXT("bridges"));
	// ---- Engine A (night 3): road bridges (docs/core/api.md 20.4b). Each run of road deck tiles along its road (one level)
	// stands on the bridge kit its clearance asks for, laid as a railway's run is; the road kit lays the carriageway on it.
	{
		TSet<FIntPoint> InRun;
		int32 RoadRuns = 0;
		for (const FIntPoint& XY : Interesting)
		{
			const wb::Tile& Deck = Map.tile(XY.X, XY.Y);
			if ((Deck.flags & wb::kTileRoadDeck) == 0) { continue; }
			const int32 X = XY.X, Y = XY.Y;
			if (InRun.Contains(FIntPoint(X, Y))) { continue; }
			// Tiles are visited west to east, south to north: this is the run's west (or south) end.
			const bool bAlongX = (wb::road_edges(Deck.road) & (2 | 8)) != 0;
			int32 Tiles = 0;
			for (;; ++Tiles)
			{
				const int32 NX = X + (bAlongX ? Tiles : 0), NY = Y + (bAlongX ? 0 : Tiles);
				if (!Map.has_tile(NX, NY)) { break; }
				const wb::Tile& Next = Map.tile(NX, NY);
				if ((Next.flags & wb::kTileRoadDeck) == 0 || Next.bridge_level != Deck.bridge_level) { break; }
				InRun.Add(FIntPoint(NX, NY));
			}
			if (Tiles == 0) { continue; }
			wb::present::StructureRun Run;
			Run.layer = wb::kLayerBridge;
			Run.axis = bAlongX ? wb::kAxisEW : wb::kAxisNS;
			Run.x = X;
			Run.y = Y;
			Run.tiles = Tiles;
			Run.level = Deck.bridge_level;
			const FWbBridgePlan Plan = WbBridge::Plan(Run, Site);
			for (const FWbBridgePlan::FPiece& Piece : Plan.Pieces)
			{
				const float Line = float(Site.SurfaceAt(Piece.Frame.O.X, Piece.Frame.O.Y) - Piece.Frame.O.Z);
				Add(Piece.Id, Piece.Frame, false, 0, false, Site.IsWet(Piece.Frame.O.X, Piece.Frame.O.Y) ? Line + 2000.0f : Line);
			}
			++RoadRuns;
			if (!bPlansLogged) { UE_LOG(LogWb, Display, TEXT("LogWb: sitefit: road %s"), *Plan.Summary); }
		}
		if (RoadRuns > 0) { UE_LOG(LogWb, Display, TEXT("LogWb: sitefit: %d road bridge(s) on decks"), RoadRuns); }
	}

	LsStage(TEXT("road bridges"));
	// ---- Buffer stops where a line ends: the red beam toward the train.
	for (const FWbRailTrack::FDeadEnd& End : Track.GetDeadEnds())
	{
		Add(TEXT("prop_rail_buffer_stop"), FWbRailFrame::Along(End.Pos - End.Dir * 1.6, End.Dir, Up));
	}

	LsStage(TEXT("buffers"));
	// ---- Turnouts: the lever beside the toe (on the drive rod's side), and a signal before a facing turnout.
	for (const FWbRailTrack::FTurnout& T : Track.GetTurnouts())
	{
		const FWbRailFrame F = FWbRailFrame::Along(T.Toe, T.Dir, Up);
		const double SideSign = T.bDivergesRight ? -1.0 : 1.0;   // the blades' drive rod points to +X, mirrored with them
		const FVector LeverPos = F.Point(FVector(2.87 * SideSign, 0.03, 0.0));
		const FWbRailFrame Lf = FWbRailFrame::Along(LeverPos, F.X * SideSign, Up);   // its front (-Y) toward the track
		Add(TEXT("prop_rail_point_lever"), Lf);
		const FWbRailAssetDef& Lever = WbRail::Asset(TEXT("prop_rail_point_lever"));
		for (const FWbRailPartDef& P : Lever.Parts)
		{
			if (P.Kind == EWbRailPart::Rotor) { Add(P.Mesh, Lf.Child(P.At).AboutY(FMath::DegreesToRadians(P.RestDeg))); }
		}
		if (T.bMainLine) { AddSignal(T.Toe - T.Dir * 14.0, T.Dir, Site); }
	}

	LsStage(TEXT("turnouts"));
	// ---- Along the long plain lines: telegraph poles on one side, mileposts on the other.
	const double PoleSpacing = FWbTune::Get().F(TEXT("rail.pole_spacing_m"), 55.0f);
	for (const wb::present::CentreLine& Line : Geometry.lines)
	{
		if (Line.kind != wb::present::LineKind::Trunk || Line.samples.size() < 2 || Line.samples.back().dist < 300.0) { continue; }
		FWbRailCurve Curve;
		Curve.Append(Line);
		const auto Clear = [&](double D) -> bool
		{
			// Not on a bridge, in a tunnel or its cutting, beside a platform, or within a turnout.
			FVector P, Tn;
			double B = 0.0;
			Curve.At(D, P, Tn, B);
			const int32 Near = FMath::Clamp(Algo::UpperBound(Curve.S, D), 1, Curve.S.Num() - 1);
			if (Curve.Layer[Near] != wb::kLayerSurface || Curve.Layer[Near - 1] != wb::kLayerSurface) { return false; }
			for (int32 Oy = -1; Oy <= 1; ++Oy)
			{
				for (int32 Ox = -1; Ox <= 1; ++Ox)
				{
					const int32 Tx = FMath::FloorToInt32(P.X / 8.0) + Ox, Ty = FMath::FloorToInt32(P.Y / 8.0) + Oy;
					if (!Map.has_tile(Tx, Ty)) { continue; }
					const wb::Tile& Tile = Map.tile(Tx, Ty);
					if (Tile.station != 0 || Tile.bridge != wb::kAxisNone || Tile.tunnel != wb::kAxisNone) { return false; }
				}
			}
			for (const FWbRailTrack::FTurnout& T : Track.GetTurnouts()) { if (FVector::Dist2D(T.Toe, P) < 30.0) { return false; } }
			return true;
		};
		int32 Index = 0;
		for (double D = 12.0; D < Curve.Length() - 6.0; D += PoleSpacing, ++Index)
		{
			if (!Clear(D)) { continue; }
			const FWbRailFrame F = Curve.FrameAt(D);
			FWbRailFrame Pole = F;
			Pole.O = F.O + F.X * 4.8;
			Pole.O.Z = Ground(Pole.O.X, Pole.O.Y);
			Pole.Z = Up;
			Pole.Y = FVector(F.Y.X, F.Y.Y, 0).GetSafeNormal();
			Pole.X = FVector::CrossProduct(Pole.Y, Up);
			AddIfItFits(TEXT("prop_rail_telegraph_pole"), Pole, Site);
			if (Index % 4 == 1)
			{
				// 3 m from the centre line on the other side, facing the track.
				FVector Post = F.O - F.X * 3.0;
				Post.Z = Ground(Post.X, Post.Y);
				AddIfItFits(TEXT("prop_rail_milepost"), FWbRailFrame::Along(Post, -Pole.X, Up), Site);
			}
		}
		// A gradient post where the line starts to climb or fall.
		for (int32 i = 1; i + 1 < Curve.S.Num(); ++i)
		{
			const bool bWasLevel = FMath::Abs(Curve.T[i - 1].Z) < 0.004, bIsLevel = FMath::Abs(Curve.T[i + 1].Z) < 0.004;
			if (bWasLevel != bIsLevel && FMath::Abs(Curve.T[i].Z) < 0.02 && Clear(Curve.S[i]))
			{
				const FWbRailFrame F = Curve.FrameAt(Curve.S[i]);
				FVector Post = F.O - F.X * 3.0;
				Post.Z = Ground(Post.X, Post.Y);
				AddIfItFits(TEXT("prop_rail_gradient_post"), FWbRailFrame::Along(Post, FVector(F.X.X, F.X.Y, 0).GetSafeNormal() * -1.0, Up), Site);
				i += 8;
			}
		}
	}

	LsStage(TEXT("poles"));
	// ---- The water crane near the departure end of the first platform, arm parked along the track.
	for (const FSignal& S : Signals)
	{
		// Beside the starting signal's track, on the other side from the signal, a little before it.
		const FVector TrackPoint = S.Frame.O + S.Frame.X * 3.2;
		const int32 Tx = FMath::FloorToInt32((TrackPoint.X - S.Dir.X * 12.0) / 8.0), Ty = FMath::FloorToInt32((TrackPoint.Y - S.Dir.Y * 12.0) / 8.0);
		if (!Map.has_tile(Tx, Ty) || Map.tile(Tx, Ty).station == 0) { continue; }
		// Abreast of where an engine's tender stands when its train is drawn up at the platform: on the side
		// that has room for it (no platform, no other track), and nowhere if neither has.
		bool bPlaced = false;
		for (const double SideSign : { 1.0, -1.0 })
		{
			const FVector Pos = TrackPoint - S.Dir * 18.0 + S.Frame.X * (2.75 * SideSign);
			const int32 Cx = FMath::FloorToInt32(Pos.X / 8.0), Cy = FMath::FloorToInt32(Pos.Y / 8.0);
			if (!Map.has_tile(Cx, Cy) || Map.tile(Cx, Cy).station == 0) { continue; }
			if (AddIfItFits(TEXT("prop_rail_water_crane"), FWbRailFrame::Along(Pos, S.Frame.X * SideSign, Up), Site)) { bPlaced = true; break; }   // its front (-Y) toward the track
		}
		if (bPlaced) { break; }
	}

	LsStage(TEXT("crane"));
	// ---- Depots. Until an engine shed is modelled a depot is the goods shed, over its tile's stub of track: the
	// track runs through it along its length, and its far door is the depot's closed end.
	static const FName DepotShed(TEXT("goods_shed_a"));
	for (const FIntPoint& XY : Interesting)
	{
		const int32 X = XY.X, Y = XY.Y;
		{
			const wb::Tile& Tile = Map.tile(X, Y);
			if (Tile.depot == 0) { continue; }
			const bool bNS = (Tile.track & wb::piece_bit(wb::kPieceNS)) != 0;
			const FVector Centre((X + 0.5) * 8.0, (Y + 0.5) * 8.0, TrackLevel(X, Y));
			// Not through Add(): a map that places goods sheds of its own must not keep the depot's from being drawn.
			const FWbRailFrame Frame = FWbRailFrame::Along(Centre, bNS ? FVector(0, 1, 0) : FVector(1, 0, 0), FVector::UpVector);
			Batches.FindOrAdd(DepotShed).Add(Frame.ToUE(FVector::ZeroVector, false));
			BatchGround.FindOrAdd(DepotShed).Add(-1000.0f);
			Fit.Add(DepotShed, Frame, 0, true);
		}
	}

	LsStage(TEXT("depots"));
	{ WB_SCOPE(LinesideFlush); Flush(Owner); }
	LsStage(TEXT("flush"));
	bPlansLogged = true;
	if (LsTotal > 10.0) { UE_LOG(LogWb, Display, TEXT("LogWb: lineside: %.1f ms:%s"), LsTotal, *LsLog); }   // perf-cpu: which part of a rebuild
	if (Signals.Num() > 0)
	{
		if (UInstancedStaticMeshComponent* C = WbRail::MakeInstances(Owner, SignalArm, 0, true))
		{
			TArray<FTransform> Xf;
			for (const FSignal& S : Signals) { Xf.Add(S.Frame.Child(S.ArmAt).AboutY(FMath::DegreesToRadians(S.Angle)).ToUE()); }
			C->AddInstances(Xf, false, true);
			Arms = C;
			Components.Add(C);
		}
	}
	Stats.Signals = Signals.Num();
}

void FWbLineside::Flush(AActor* Owner)
{
	// Everything is handed over by chunk of the map (FWbInstanceChunks): only chunks whose instances differ are written.
	TMap<FName, FWbRailBatch> Out;
	for (TPair<FName, TArray<FTransform>>& Pair : Batches)
	{
		if (Pair.Value.Num() == 0) { continue; }
		// Track-family meshes use the bend material: give them the neutral custom data it expects.
		const bool bTrackMesh = Pair.Key.ToString().StartsWith(TEXT("track_"));
		FWbRailBatch& Batch = Out.Add(Pair.Key);
		Batch.Floats = bTrackMesh ? FWbRailTrack::CustomFloats : WbWeather::NumFloats;
		int32 InWater = 0;
		if (bTrackMesh)
		{
			Batch.Custom.SetNumZeroed(Pair.Value.Num() * Batch.Floats);
		}
		else
		{
			// Everything beside the line weathers by where it stands: its own seed and an age from its kind's range
			// (platforms, walls and viaduct arches share theirs over a stretch, so a run of them reads as one thing).
			const FWbAssetInfo* Info = FWbAssets::Get().Find(Pair.Key);
			// A sidecar may say how damp its piece stands (a pier in water: 0.9).
			double SidecarDamp = -1.0;
			if (Info && Info->Sidecar.IsValid()) { Info->Sidecar->TryGetNumberField(TEXT("damp"), SidecarDamp); }
			const TArray<float>* Grounds = BatchGround.Find(Pair.Key);
			Batch.Custom.SetNumUninitialized(Pair.Value.Num() * WbWeather::NumFloats);
			for (int32 i = 0; i < Pair.Value.Num(); ++i)
			{
				FWbWeatherInstance Weather = Info ? WbWeather::ForPlaced(*Info, Wb::ToMap(Pair.Value[i].GetLocation())) : FWbWeatherInstance();
				if (SidecarDamp >= 0.0) { Weather.Damp = FMath::Max(Weather.Damp, float(SidecarDamp)); }
				if (Grounds && Grounds->IsValidIndex(i))
				{
					Weather.bInWater = (*Grounds)[i] > 1000.0f;
					Weather.Ground = Weather.bInWater ? (*Grounds)[i] - 2000.0f : (*Grounds)[i];
					InWater += Weather.bInWater ? 1 : 0;
				}
				WbWeather::Fill(&Batch.Custom[i * WbWeather::NumFloats], 0.5f, 1.0f, Weather);
			}
		}
		Batch.Transforms = MoveTemp(Pair.Value);
		if (!bTrackMesh && Pair.Key.ToString().StartsWith(TEXT("bridge_"))) { UE_LOG(LogWb, Verbose, TEXT("LogWb: sitefit: %s: %d laid, %d standing in water"), *Pair.Key.ToString(), Batch.Transforms.Num(), InWater); }
	}
	Chunks.ChunkM = FMath::Max(double(FWbTune::Get().F(TEXT("rail.chunk_m"), 128.0f)), 16.0);
	Chunks.Commit(Owner, Out, WbWeather::NumFloats);
	Stats.Instances += Chunks.GetStats().Instances;
	Stats.Components += Chunks.GetStats().Components;
	Batches.Reset();
	BatchGround.Reset();
}

void FWbLineside::Update(const FWbTrainRender& Trains, double DeltaSeconds)
{
	const float Dt = float(FMath::Clamp(DeltaSeconds, 0.0, 0.1));
	for (auto It = Whistled.CreateIterator(); It; ++It)
	{
		It.Value() -= Dt;
		if (It.Value() <= 0.0f) { It.RemoveCurrent(); }
	}
	UInstancedStaticMeshComponent* C = Arms.Get();
	// Every signal looks at every train: fine for a railway, not for the scale spike's 3,000 stations.
	// (When the core has signals of its own, their aspects come from the snapshot and this search goes.)
	if (!C || Signals.Num() == 0 || Signals.Num() > 4096) { return; }
	const TArray<FWbTrainState>& States = Trains.GetTrains();
	const TArray<FWbRailFrame>& Bodies = Trains.GetBodies();
	bool bMoved = false;
	TArray<FTransform> Xf;
	Xf.Reserve(Signals.Num());
	for (FSignal& S : Signals)
	{
		const FVector At = S.Frame.O + S.Frame.X * 3.2;   // the point of its track abreast of the post
		bool bClear = S.Ref != 0xFFFFFFFFu && ClearNow.Contains(S.Ref);   // a path signal shows what the simulation says
		for (const FWbTrainState& Train : States)
		{
			if (S.Ref != 0xFFFFFFFFu) { break; }
			if (Train.NumVehicles == 0 || !Bodies.IsValidIndex(Train.FirstVehicle)) { continue; }
			const FWbRailFrame& Loco = Bodies[Train.FirstVehicle];
			const FVector Heading = -Loco.Y;
			const FVector ToSignal = At - Loco.O;
			const double Ahead = FVector::DotProduct(ToSignal, S.Dir);
			const double Aside = (ToSignal - S.Dir * Ahead).Size2D();
			const bool bComing = FVector::DotProduct(Heading, S.Dir) > 0.6 && Ahead > -18.0 && Ahead < 240.0 && Aside < FMath::Max(6.0, Ahead * 0.5);
			const bool bGoing = Train.Speed > 0.05 || Whistled.Contains(Train.Id) || wb::TrainState(Train.State) == wb::TrainState::Starting;
			if (bComing && bGoing) { bClear = true; break; }
		}
		// A weighted arm: it drops smartly and settles with a small bounce.
		// perf-cpu: in steps of at most 10 ms (at the fastest speed the game's step is 0.1 s, where this spring is unstable:
		// the arms' angles grew without bound and a frame that sent them took 0.7 to 11 s)
		const double Target = bClear ? S.ClearDeg : 0.0;
		const double Before = S.Angle;
		const int32 Sub = FMath::Clamp(FMath::CeilToInt32(Dt / 0.01f), 1, 16);
		const double H = double(Dt) / Sub;
		for (int32 K = 0; K < Sub; ++K)
		{
			const double Accel = 150.0 * (Target - S.Angle) - 13.0 * S.Rate;
			S.Rate += Accel * H;
			S.Angle += S.Rate * H;
		}
		if (!FMath::IsFinite(S.Angle) || !FMath::IsFinite(S.Rate)) { S.Angle = Target; S.Rate = 0.0; }
		bMoved = bMoved || FMath::Abs(S.Angle - Before) > 1e-4;
		Xf.Add(S.Frame.Child(S.ArmAt).AboutY(FMath::DegreesToRadians(S.Angle)).ToUE());
	}
	if (bMoved) { C->BatchUpdateInstancesTransforms(0, Xf, true, true, false); }
}

void FWbLineside::DriveMapSignals(TArray<AWbObjects::FMovingPart>& Parts, const FWbTrainRender& Trains) const
{
	const TArray<FWbTrainState>& States = Trains.GetTrains();
	const TArray<FWbRailFrame>& Bodies = Trains.GetBodies();
	for (AWbObjects::FMovingPart& M : Parts)
	{
		if (!M.bSignal) { continue; }
		bool bClear = false;
		for (const FWbTrainState& Train : States)
		{
			if (Train.NumVehicles == 0 || !Bodies.IsValidIndex(Train.FirstVehicle)) { continue; }
			const FWbRailFrame& Loco = Bodies[Train.FirstVehicle];
			const FVector Heading = FVector(-Loco.Y.X, -Loco.Y.Y, 0.0).GetSafeNormal();
			const FVector ToSignal = FVector(M.PosM.X - Loco.O.X, M.PosM.Y - Loco.O.Y, 0.0);
			const double Ahead = FVector::DotProduct(ToSignal, Heading);
			const double Aside = (ToSignal - Heading * Ahead).Size();
			const bool bComing = Ahead > -18.0 && Ahead < 200.0 && Aside < FMath::Max(8.0, Ahead * 0.5);
			const bool bGoing = Train.Speed > 0.05 || Whistled.Contains(Train.Id) || wb::TrainState(Train.State) == wb::TrainState::Starting;
			if (bComing && bGoing) { bClear = true; break; }
		}
		M.Target = bClear ? M.ClearDeg : M.RestDeg;
	}
}
