#include "WbLineside.h"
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

void FWbLineside::Add(FName Mesh, const FWbRailFrame& Frame, bool bMirror)
{
	if (Skip.Contains(Mesh)) { return; }
	Batches.FindOrAdd(Mesh).Add(Frame.ToUE(FVector::ZeroVector, bMirror));
}

void FWbLineside::AddSignal(const FVector& TrackPoint, const FVector& TravelDir)
{
	if (Skip.Contains(SignalPost)) { return; }
	// 3.2 m left of its track, its front toward the approaching train.
	FWbRailFrame F = FWbRailFrame::Along(TrackPoint, TravelDir, Up);
	F.O = TrackPoint - F.X * 3.2;
	FSignal S;
	S.Frame = F;
	S.Dir = TravelDir.GetSafeNormal();
	const FWbRailAssetDef& Def = WbRail::Asset(SignalPost);
	for (const FWbRailPartDef& P : Def.Parts)
	{
		if (P.Kind == EWbRailPart::Rotor) { S.ArmAt = P.At; S.ClearDeg = P.ActiveDeg; S.Angle = P.RestDeg; }
	}
	Signals.Add(S);
	Add(SignalPost, F);
}

void FWbLineside::Build(AActor* Owner, const wb::Map& Map, const wb::present::TrackGeometry& Geometry, const FWbRailTrack& Track, const TSet<FName>& Placed, TFunctionRef<double(double, double)> Ground)
{
	Skip = Placed;
	// A lever placed by the map brings its arm with it.
	if (Skip.Contains(TEXT("prop_rail_point_lever"))) { Skip.Add(TEXT("prop_rail_point_lever_arm")); }
	for (const TWeakObjectPtr<UInstancedStaticMeshComponent>& C : Components) { if (C.IsValid()) { C->DestroyComponent(); } }
	Components.Reset();
	Batches.Reset();
	Signals.Reset();
	Stats = FStats();
	const int32 W = Map.width(), H = Map.height();

	// ---- Platforms: a module per platform tile, ramps beyond both ends, a canopy along an island.
	const auto PlatformSide = [&](int32 X, int32 Y, uint8 Flag, FVector& OutSide, FVector& OutAlong) -> bool
	{
		if (!Map.has_tile(X, Y)) { return false; }
		const wb::Tile& Tile = Map.tile(X, Y);
		if (Tile.station == 0 || (Tile.flags & Flag) == 0) { return false; }
		const bool bNS = (Tile.track & wb::piece_bit(wb::kPieceNS)) != 0;
		// A is the west side of a north-south track, the south side of an east-west one.
		OutSide = bNS ? FVector(-1, 0, 0) : FVector(0, -1, 0);
		if (Flag == wb::kTilePlatformB) { OutSide = -OutSide; }
		OutAlong = bNS ? FVector(0, 1, 0) : FVector(1, 0, 0);
		return true;
	};
	for (int32 Y = 0; Y < H; ++Y)
	{
		for (int32 X = 0; X < W; ++X)
		{
			for (const uint8 Flag : { wb::kTilePlatformA, wb::kTilePlatformB })
			{
				FVector Side, Along;
				if (!PlatformSide(X, Y, Flag, Side, Along)) { continue; }
				const FVector Centre((X + 0.5) * 8.0, (Y + 0.5) * 8.0, double(Map.corner(X, Y)));
				// An island: the next track over has a platform facing this one.
				const int32 Nx = X + FMath::RoundToInt32(Side.X), Ny = Y + FMath::RoundToInt32(Side.Y);
				FVector OtherSide, OtherAlong;
				const uint8 Facing = Flag == wb::kTilePlatformA ? wb::kTilePlatformB : wb::kTilePlatformA;
				const bool bIsland = PlatformSide(Nx, Ny, Facing, OtherSide, OtherAlong);
				const FWbRailFrame F = SideFrame(Centre, Side);
				Add(bIsland ? FName(TEXT("platform_side_plain_8m")) : FName(TEXT("platform_side_8m")), F);
				// Ramps where the platform ends. platform_ramp_8m goes after the last module toward the frame's +Y.
				for (const int32 Step : { 1, -1 })
				{
					const FVector Next = F.Y * double(Step);
					const int32 Ex = X + FMath::RoundToInt32(Next.X), Ey = Y + FMath::RoundToInt32(Next.Y);
					FVector S2, A2;
					if (PlatformSide(Ex, Ey, Flag, S2, A2) || !Map.has_tile(Ex, Ey)) { continue; }
					const FVector C2((Ex + 0.5) * 8.0, (Ey + 0.5) * 8.0, Centre.Z);
					Add(Step > 0 ? FName(TEXT("platform_ramp_8m")) : FName(TEXT("platform_ramp_8m_m")), SideFrame(C2, Side));
				}
				// The canopy stands on the island's centre line (the tile edge between the two tracks); placed once, from the A side.
				if (bIsland && Flag == wb::kTilePlatformB)
				{
					int32 Before = 0, After = 0;
					FVector S2, A2;
					while (PlatformSide(X - FMath::RoundToInt32(Along.X) * (Before + 1), Y - FMath::RoundToInt32(Along.Y) * (Before + 1), Flag, S2, A2)) { ++Before; }
					while (PlatformSide(X + FMath::RoundToInt32(Along.X) * (After + 1), Y + FMath::RoundToInt32(Along.Y) * (After + 1), Flag, S2, A2)) { ++After; }
					const int32 Keep = FMath::RoundToInt32(FWbTune::Get().F(TEXT("rail.canopy_margin_tiles"), 3.0f));
					if (Before >= Keep && After >= Keep)
					{
						const FWbRailFrame Cf = FWbRailFrame::Along(Centre + Side * 4.0, Along, Up);
						Add(TEXT("platform_canopy_8m"), Cf);
						if (Before == Keep) { Add(TEXT("platform_canopy_end"), Cf.Child(FVector(0, -4, 0))); }
						if (After == Keep) { Add(TEXT("platform_canopy_end"), FWbRailFrame::Along(Cf.Point(FVector(0, 4, 0)), -Along, Up)); }
					}
				}
			}
		}
	}

	// ---- Signals at the ends of every platform road that runs on, one for each direction of departure.
	for (int32 Y = 0; Y < H; ++Y)
	{
		for (int32 X = 0; X < W; ++X)
		{
			const wb::Tile& Tile = Map.tile(X, Y);
			if (Tile.station == 0 || Tile.track == 0) { continue; }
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
				const FVector Dir(Dx * Step, Dy * Step, 0);
				const FVector End = FVector((X + 0.5) * 8.0, (Y + 0.5) * 8.0, double(Map.corner(X, Y))) + Dir * 4.0;
				AddSignal(End + Dir * 10.5, Dir);
			}
		}
	}

	// ---- The viaduct under every bridge run; portals at both mouths of every tunnel.
	for (const wb::present::StructureRun& Run : Geometry.structures)
	{
		const bool bEW = Run.axis == wb::kAxisEW;
		const FVector Along = bEW ? FVector(1, 0, 0) : FVector(0, 1, 0);
		const FVector Start = bEW ? FVector(Run.x * 8.0, (Run.y + 0.5) * 8.0, double(Run.level)) : FVector((Run.x + 0.5) * 8.0, Run.y * 8.0, double(Run.level));
		const double Length = Run.tiles * 8.0;
		if (Run.layer == wb::kLayerBridge)
		{
			for (int32 i = 0; i < Run.tiles; ++i)
			{
				Add(TEXT("viaduct_arch_8m"), FWbRailFrame::Along(Start + Along * (i * 8.0 + 4.0), Along, Up));
			}
			Add(TEXT("viaduct_abutment"), FWbRailFrame::Along(Start + Along * Length, Along, Up));
			Add(TEXT("viaduct_abutment"), FWbRailFrame::Along(Start, -Along, Up));
			// Where the valley is shallow a pier gets a plinth sleeve at the ground or the water line.
			for (int32 i = 0; i <= Run.tiles; ++i)
			{
				const FVector Pier = Start + Along * (i * 8.0);
				const double G = Ground(Pier.X, Pier.Y);
				if (G > Run.level - 12.0 && G < Run.level - 5.5)
				{
					FWbRailFrame F = FWbRailFrame::Along(Pier, Along, Up);
					F.O.Z = G + 1.0;
					Add(TEXT("viaduct_pier_base"), F);
				}
			}
		}
		else if (Run.layer == wb::kLayerTunnel)
		{
			// The portal's open air is its -Y, the hill its +Y.
			Add(TEXT("tunnel_portal_a"), FWbRailFrame::Along(Start + Along * PortalInset(Run.portal_a_m), Along, Up));
			Add(TEXT("tunnel_portal_a"), FWbRailFrame::Along(Start + Along * (Length - PortalInset(Run.portal_b_m)), -Along, Up));
		}
	}

	// ---- Buffer stops where a line ends: the red beam toward the train.
	for (const FWbRailTrack::FDeadEnd& End : Track.GetDeadEnds())
	{
		Add(TEXT("prop_rail_buffer_stop"), FWbRailFrame::Along(End.Pos - End.Dir * 1.6, End.Dir, Up));
	}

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
		if (T.bMainLine) { AddSignal(T.Toe - T.Dir * 14.0, T.Dir); }
	}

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
			Add(TEXT("prop_rail_telegraph_pole"), Pole);
			if (Index % 4 == 1)
			{
				// 3 m from the centre line on the other side, facing the track.
				FVector Post = F.O - F.X * 3.0;
				Post.Z = Ground(Post.X, Post.Y);
				Add(TEXT("prop_rail_milepost"), FWbRailFrame::Along(Post, -Pole.X, Up));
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
				Add(TEXT("prop_rail_gradient_post"), FWbRailFrame::Along(Post, FVector(F.X.X, F.X.Y, 0).GetSafeNormal() * -1.0, Up));
				i += 8;
			}
		}
	}

	// ---- The water crane near the departure end of the first platform, arm parked along the track.
	for (const FSignal& S : Signals)
	{
		// Beside the starting signal's track, on the other side from the signal, a little before it.
		const FVector TrackPoint = S.Frame.O + S.Frame.X * 3.2;
		const int32 Tx = FMath::FloorToInt32((TrackPoint.X - S.Dir.X * 12.0) / 8.0), Ty = FMath::FloorToInt32((TrackPoint.Y - S.Dir.Y * 12.0) / 8.0);
		if (!Map.has_tile(Tx, Ty) || Map.tile(Tx, Ty).station == 0) { continue; }
		// Abreast of where an engine's tender stands when its train is drawn up at the platform.
		const FVector Pos = TrackPoint - S.Dir * 28.5 + S.Frame.X * 2.75;
		Add(TEXT("prop_rail_water_crane"), FWbRailFrame::Along(Pos, S.Frame.X, Up));   // its front (-Y) toward the track
		break;
	}

	Flush(Owner);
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
	for (TPair<FName, TArray<FTransform>>& Pair : Batches)
	{
		if (Pair.Value.Num() == 0) { continue; }
		// Track-family meshes use the bend material: give them the neutral custom data it expects.
		const bool bTrackMesh = Pair.Key.ToString().StartsWith(TEXT("track_"));
		UInstancedStaticMeshComponent* C = WbRail::MakeInstances(Owner, Pair.Key, bTrackMesh ? FWbRailTrack::CustomFloats : WbWeather::NumFloats, false);
		if (!C) { continue; }
		C->AddInstances(Pair.Value, false, true);
		if (!bTrackMesh)
		{
			// Everything beside the line weathers by where it stands: its own seed and an age from its kind's range
			// (platforms, walls and viaduct arches share theirs over a stretch, so a run of them reads as one thing).
			const FWbAssetInfo* Info = FWbAssets::Get().Find(Pair.Key);
			for (int32 i = 0; i < Pair.Value.Num(); ++i)
			{
				float Data[WbWeather::NumFloats];
				WbWeather::Fill(Data, 0.5f, 1.0f, Info ? WbWeather::ForPlaced(*Info, Wb::ToMap(Pair.Value[i].GetLocation())) : FWbWeatherInstance());
				C->SetCustomData(i, MakeArrayView(Data, WbWeather::NumFloats), i + 1 == Pair.Value.Num());
			}
		}
		Components.Add(C);
		Stats.Instances += Pair.Value.Num();
		++Stats.Components;
	}
	Batches.Reset();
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
	if (!C || Signals.Num() == 0 || Signals.Num() > 128) { return; }
	const TArray<FWbTrainState>& States = Trains.GetTrains();
	const TArray<FWbRailFrame>& Bodies = Trains.GetBodies();
	bool bMoved = false;
	TArray<FTransform> Xf;
	Xf.Reserve(Signals.Num());
	for (FSignal& S : Signals)
	{
		const FVector At = S.Frame.O + S.Frame.X * 3.2;   // the point of its track abreast of the post
		bool bClear = false;
		for (const FWbTrainState& Train : States)
		{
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
		const double Target = bClear ? S.ClearDeg : 0.0;
		const double Accel = 150.0 * (Target - S.Angle) - 13.0 * S.Rate;
		S.Rate += Accel * Dt;
		const double Before = S.Angle;
		S.Angle += S.Rate * Dt;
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
