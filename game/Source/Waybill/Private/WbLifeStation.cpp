// Ambient life: the platforms and the trains, the porter and the guard, and the carts on the roads.
#include "WbLife.h"
#include "WbLifeShared.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbRailSim.h"
#include "WbSimBridge.h"
#include "WbTerrain.h"
#include "WbTune.h"
#include "WbWeather.h"

#include <algorithm>

using namespace WbLife;

namespace
{
	// A passenger's round (FAgent::Stage).
	enum : uint8 { Waiting = 0, Pacing = 1, ToCoach = 2, Boarding = 3, Aboard = 4, BackToPlace = 5, GettingDown = 6, ToVillage = 7, InAtDoor = 8, Indoors = 9, ToPlatform = 10, OutOfDoor = 11, AtTheStep = 12, UpTheStep = 13 };
	constexpr double StepAcross = 1.90;      // where the step-up clip begins: it carries the figure 0.5 m in and 0.3 m up
	constexpr uint8 Dwelling = 4;       // wb::TrainState
	constexpr double StandAcross = 2.15;    // where a passenger stands to board, metres from the track centre
	constexpr double CoachSide = 1.05;      // the coach's doorway
}

void AWbLife::BuildStations()
{
	for (int32 P = 0; P < World.Platforms.Num(); ++P)
	{
		FStation S;
		S.Platform = P;
		Stations.Add(S);
	}
	const auto PlatformOf = [this](const FVector2D& Pos, double Slack) -> int32
	{
		int32 Best = -1;
		double BestD = 1e9;
		for (int32 P = 0; P < World.Platforms.Num(); ++P)
		{
			const FWbLifePlatform& Pl = World.Platforms[P];
			const FVector2D R = Pos - Pl.Start;
			const double Along = FVector2D::DotProduct(R, Pl.Along), Across = FVector2D::DotProduct(R, Pl.Side);
			if (Along < -Slack || Along > Pl.Length + Slack || Across < 1.2 - Slack || Across > 4.4 + Slack) { continue; }
			const double D = FMath::Abs(Across - 2.8);
			if (D < BestD) { BestD = D; Best = P; }
		}
		return Best;
	};
	for (int32 I = 0; I < Agents.Num(); ++I)
	{
		FAgent& A = Agents[I];
		if (A.Role == ERole::Passenger)
		{
			const int32 P = PlatformOf(A.Home, 0.3);
			if (P < 0) { A.Role = ERole::Stand; continue; }
			A.Group = P;
			A.Target = Stations[P].Places.Add(A.Home);
			Stations[P].PlaceOf.Add(I);
			Stations[P].Crowd.Add(I);
			A.Stage = Waiting;
			StopAt(A, Range(A.Rng, 4.0, 40.0), EWbClip::Idle, true, A.HomeYaw);
		}
		else if (A.Role == ERole::Porter || A.Role == ERole::Guard)
		{
			const int32 P = PlatformOf(A.Home, 6.0);
			A.Group = P;
			if (P < 0) { A.Role = ERole::Stand; continue; }
			if (A.Role == ERole::Guard) { Stations[P].Guard = I; }
			else if (Stations[P].Porter < 0) { Stations[P].Porter = I; }
			else { A.Role = ERole::Stand; }
		}
	}
	// The porter's trolley: the one that stands by him.
	for (FStation& S : Stations)
	{
		if (S.Porter < 0) { continue; }
		double Best = 6.0 * 6.0;
		for (int32 I = 0; I < Agents.Num(); ++I)
		{
			const double D = FVector2D::DistSquared(Agents[I].Home, Agents[S.Porter].Home);
			if (Agents[I].Role == ERole::Thing && Agents[I].Placed.ToString().Contains(TEXT("trolley")) && D < Best) { Best = D; S.Trolley = I; }
		}
		Agents[S.Porter].Partner = S.Trolley;
	}
	for (FAgent& A : Agents)
	{
		if (A.Role == ERole::Thing) { A.Now.Z = World.SurfaceZ(A.Home.X, A.Home.Y); A.Was = A.Now; }
	}
	// Can the village be reached from each platform (over the footbridge, through the building, down a ramp)?
	for (int32 P = 0; P < Stations.Num(); ++P)
	{
		if (Stations[P].Places.Num() == 0 || World.Doors.Num() == 0) { continue; }
		int32 Door = -1;
		for (int32 D = 0; D < World.Doors.Num(); ++D) { if (!World.Doors[D].bPlatformSide && World.Doors[D].Kind != 6 && (Door < 0 || FVector2D::DistSquared(World.Doors[D].Out, Stations[P].Places[0]) < FVector2D::DistSquared(World.Doors[Door].Out, Stations[P].Places[0]))) { Door = D; } }
		TArray<FWbLifePathPoint> Path;
		double Length = 0.0;
		int32 OverLinks = 0;
		const bool bWay = Door >= 0 && World.FindPath(Stations[P].Places[0], World.Doors[Door].Out, Path, &Length);
		for (const FWbLifePathPoint& Pt : Path) { OverLinks += Pt.Link >= 0 ? 1 : 0; }
		UE_LOG(LogWb, Display, TEXT("LogWb: life: platform %d: %d wait; to the nearest house door %s (%.0f m, %d links: the footbridge or the station building)"),
			P, Stations[P].Places.Num(), bWay ? TEXT("there is a way") : TEXT("THERE IS NO WAY"), Length, OverLinks);
	}
	// Those who are on the train when it first comes in: as many again as a third of each crowd.
	for (int32 P = 0; P < Stations.Num(); ++P)
	{
		const int32 Crowd = Stations[P].Crowd.Num();
		if (Crowd < 4) { continue; }
		const int32 Extra = FMath::Max(3, Crowd / 3);
		for (int32 E = 0; E < Extra; ++E)
		{
			const FAgent& Like = Agents[Stations[P].Crowd[(E * 7 + 3) % Crowd]];
			FAgent A;
			A.Kind = Like.Kind;
			A.Placed = Like.Placed;
			A.Seed = Like.Seed * 747796405u + uint32(E) * 2891336453u + 11u;
			A.Rng = A.Seed | 1u;
			A.Scale = Like.Scale;
			A.Role = ERole::Passenger;
			A.Group = P;
			A.Home = Like.Home;
			A.HomeYaw = Like.HomeYaw;
			A.Cruise = Like.Cruise * Range(A.Rng, 0.94, 1.06);
			A.Side = Like.Side;
			A.Slot = Render.Add(A.Kind, A.Seed);
			A.Now = Like.Now;
			A.Now.bHidden = true;
			A.Was = A.Now;
			A.Stage = Aboard;
			A.Target = -1;
			Stations[P].Crowd.Add(Agents.Add(MoveTemp(A)));
		}
	}
}

// >>> rail (building): stations a player builds
void AWbLife::OnRailwayChanged()
{
	if (!bBegun || bOff || bReview || !Terrain || !Rail || Agents.Num() == 0) { return; }
	const std::shared_ptr<const wb::Snapshot> Snap = Rail->Snapshot();
	if (!Snap || !Snap->map) { return; }
	const wb::Map& Map = Snap->map->map;
	// The station tiles as a number: the walkable world is only worked out again when platforms came or went.
	uint64 Seen = 1469598103934665603ull;
	for (wb::u32 i = 0; i < Map.tile_count(); ++i)
	{
		const wb::Tile& T = Map.tile_at(i);
		if (T.station != 0 && (T.flags & (wb::kTilePlatformA | wb::kTilePlatformB)) != 0) { Seen = (Seen ^ (uint64(i) * 8 + (T.flags & 6))) * 1099511628211ull; }
	}
	// The world as it stands knows World.Platforms: when their number and places match the tiles, nothing changed.
	if (PlatformsSeen == 0)
	{
		// The first change of the track since the game began: what was there then is what World.Platforms holds.
		int32 Tiles = 0;
		for (const FWbLifePlatform& P : World.Platforms) { Tiles += FMath::RoundToInt32(P.Length / 8.0); }
		int32 Now = 0;
		for (wb::u32 i = 0; i < Map.tile_count(); ++i)
		{
			const wb::Tile& T = Map.tile_at(i);
			if (T.station == 0) { continue; }
			Now += (T.flags & wb::kTilePlatformA) ? 1 : 0;
			Now += (T.flags & wb::kTilePlatformB) ? 1 : 0;
		}
		PlatformsSeen = Now == Tiles ? Seen : ~Seen;   // the same number of platform tiles: take it that nothing changed
	}
	if (Seen == PlatformsSeen) { return; }
	PlatformsSeen = Seen;
	const double T0 = FPlatformTime::Seconds();
	// The walkable world again, with the new platforms in it; every station finds its platform in the new list.
	const TArray<FWbLifePlatform> Old = World.Platforms;
	World.Build(*Terrain, Rail.Get());
	for (const FVector3d& S : Still) { if (S.Z > 0.0) { World.AddObstacle(FVector2D(S.X, S.Y), S.Z); } }
	World.MarkTight();
	TArray<bool> Taken;
	Taken.Init(false, World.Platforms.Num());
	for (FStation& S : Stations)
	{
		int32 Now = -1;
		if (Old.IsValidIndex(S.Platform))
		{
			for (int32 P = 0; P < World.Platforms.Num(); ++P)
			{
				if (!Taken[P] && World.Platforms[P].Start.Equals(Old[S.Platform].Start, 0.01) && World.Platforms[P].Side.Equals(Old[S.Platform].Side, 0.01)) { Now = P; break; }
			}
		}
		if (Now >= 0) { Taken[Now] = true; S.Platform = Now; continue; }
		// Its platform was taken up: whoever waited there stands where he is; the station keeps a platform to read
		// (the first), and nobody is sent to it.
		for (const int32 I : S.Crowd) { if (Agents.IsValidIndex(I)) { Agents[I].Role = ERole::Stand; } }
		S.Crowd.Reset(); S.Places.Reset(); S.PlaceOf.Reset();
		S.Platform = 0;
	}
	// New platforms: a station each, and a few travellers who wait.
	static const TCHAR* Names[] = { TEXT("person_traveller_a"), TEXT("person_traveller_b"), TEXT("person_woman_a"), TEXT("person_man_a"), TEXT("person_woman_b"), TEXT("person_man_b") };
	TArray<int32> Kinds;
	TArray<FName> KindNames;
	for (const TCHAR* Name : Names)
	{
		const int32 K = Render.KindOf(Name);
		if (K >= 0 && Render.Kind(K).bVat && Render.Kind(K).Has(EWbClip::Walk)) { Kinds.Add(K); KindNames.Add(Name); }
	}
	const int32 Crowd = FMath::Clamp(FMath::RoundToInt32(FWbTune::Get().F(TEXT("life.new_platform_crowd"), 4.0f)), 0, 24);
	int32 Added = 0, People = 0;
	for (int32 P = 0; P < World.Platforms.Num(); ++P)
	{
		if (Taken[P] || World.Platforms.Num() == 0) { continue; }
		const FWbLifePlatform& Pl = World.Platforms[P];
		FStation S;
		S.Platform = P;
		const int32 StationIndex = Stations.Add(S);
		++Added;
		for (int32 E = 0; E < Crowd && Kinds.Num() > 0; ++E)
		{
			FAgent A;
			A.Seed = uint32(FMath::RoundToInt32(Pl.Start.X * 7.0 + Pl.Start.Y * 13.0)) * 747796405u + uint32(E) * 2891336453u + uint32(P) * 977u + 11u;
			A.Rng = A.Seed | 1u;
			const int32 Pick = int32(Rand01(A.Rng) * Kinds.Num()) % Kinds.Num();
			A.Kind = Kinds[Pick];
			A.Placed = A.Cast = KindNames[Pick];
			if (const FName Want = Dress(A.Placed, A.Seed, false); !Want.IsNone())      // the clothes of the year
			{
				const int32 K = Render.KindOf(Want);
				if (K >= 0 && Render.Kind(K).bVat && Render.Kind(K).Has(EWbClip::Walk)) { A.Kind = K; }
			}
			A.Scale = float(Range(A.Rng, 0.96, 1.04));
			A.Role = ERole::Passenger;
			A.Group = StationIndex;
			// Along the level part of the platform, back from its edge, facing the track.
			A.Home = Pl.At(Range(A.Rng, FMath::Min(9.5, Pl.Length * 0.5), FMath::Max(Pl.Length - 9.5, Pl.Length * 0.5)), Range(A.Rng, 2.3, 3.7));
			A.HomeYaw = YawOf(-Pl.Side);
			A.Cruise = Range(A.Rng, 1.1, 1.4);
			A.Slot = Render.Add(A.Kind, A.Seed);
			A.Now.Pos = A.Home;
			A.Now.Z = World.SurfaceZ(A.Home.X, A.Home.Y);
			A.Now.Yaw = A.HomeYaw;
			const FWbLifeKind& K = Render.Kind(A.Kind);
			A.Now.Anim.Play(K.Resolve(EWbClip::Idle), 0.0);
			A.Now.Anim.Frame = Rand01(A.Rng) * K.Clips[A.Now.Anim.Clip].Frames;
			A.Was = A.Now;
			A.Stage = Waiting;
			const int32 Index = Agents.Add(MoveTemp(A));
			FAgent& Made = Agents[Index];
			Made.Target = Stations[StationIndex].Places.Add(Made.Home);
			Stations[StationIndex].PlaceOf.Add(Index);
			Stations[StationIndex].Crowd.Add(Index);
			StopAt(Made, Range(Made.Rng, 4.0, 40.0), EWbClip::Idle, true, Made.HomeYaw);
			++People;
		}
		// And two who are on the first train to stop here: somebody gets off (as at the map's own stations).
		for (int32 E = 0; E < FMath::Min(Crowd, 2) && Stations[StationIndex].Crowd.Num() > 0; ++E)
		{
			const FAgent Like = Agents[Stations[StationIndex].Crowd[E % Stations[StationIndex].Crowd.Num()]];
			FAgent A;
			A.Kind = Like.Kind;
			A.Placed = Like.Placed;
			A.Seed = Like.Seed * 747796405u + uint32(E) * 2891336453u + 11u;
			A.Rng = A.Seed | 1u;
			A.Scale = Like.Scale;
			A.Role = ERole::Passenger;
			A.Group = StationIndex;
			A.Home = Like.Home;
			A.HomeYaw = Like.HomeYaw;
			A.Cruise = Like.Cruise * Range(A.Rng, 0.94, 1.06);
			A.Side = Like.Side;
			A.Slot = Render.Add(A.Kind, A.Seed);
			A.Now = Like.Now;
			A.Now.bHidden = true;
			A.Was = A.Now;
			A.Stage = Aboard;
			A.Target = -1;
			const int32 Index = Agents.Add(MoveTemp(A));
			Stations[StationIndex].Crowd.Add(Index);
		}
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: life: the railway changed: %d platforms now, %d new with %d people waiting; the walkable world rebuilt in %.0f ms"),
		World.Platforms.Num(), Added, People, (FPlatformTime::Seconds() - T0) * 1000.0);
}
// <<< rail

// What stands at each platform this step, where its doors are, and when it will go.
// >>> rail (building): a station's crowd follows the passengers the simulation has waiting there: about one figure
// for four waiting. Short of that, one who is indoors in the village comes out for the train; with nobody indoors,
// somebody new sets out from a door near the station. The crowd thins again as trains take them away.
void AWbLife::TopUpCrowds(double Dt)
{
	if (!Rail) { return; }
	const std::shared_ptr<const wb::Snapshot> Snap = Rail->Snapshot();
	if (!Snap || !Snap->map || !Snap->map->content || Snap->stations.size() != Snap->map->stations.size()) { return; }
	int32 Pass = -1;
	for (size_t c = 0; c < Snap->map->content->cargo.size(); ++c) { if (Snap->map->content->cargo[c].id == "passengers") { Pass = int32(c); break; } }
	if (Pass < 0) { return; }
	const float PerFigure = FWbTune::Get().F(TEXT("life.waiting_per_figure"), 4.0f);
	for (int32 Si = 0; Si < Stations.Num(); ++Si)
	{
		FStation& S = Stations[Si];
		S.TopUp -= Dt;
		if (S.TopUp > 0.0 || !World.Platforms.IsValidIndex(S.Platform)) { continue; }
		S.TopUp = 2.5;
		const FWbLifePlatform& Pl = World.Platforms[S.Platform];
		// Its station: the one whose tiles hold the platform's middle (a tile's station is a slot, not an id).
		const FVector2D Mid = Pl.At(Pl.Length * 0.5, 0.0);
		const int32 TX = FMath::FloorToInt32(Mid.X / 8.0), TY = FMath::FloorToInt32(Mid.Y / 8.0);
		const wb::Map& Map = Snap->map->map;
		if (TX < 0 || TY < 0 || TX >= Map.width() || TY >= Map.height()) { continue; }
		const wb::u32 Tile = Map.tile_index(TX, TY);
		int32 Waiting = -1;
		for (size_t k = 0; k < Snap->map->stations.size(); ++k)
		{
			const std::vector<wb::u32>& Tiles = Snap->map->stations[k].tiles;
			if (!std::binary_search(Tiles.begin(), Tiles.end(), Tile)) { continue; }
			if (Pass < int32(Snap->stations[k].cargo.size())) { Waiting = int32(Snap->stations[k].cargo[size_t(Pass)].waiting); }
			break;
		}
		if (Waiting < 0) { continue; }
		const int32 Target = FMath::Clamp(FMath::RoundToInt32(float(Waiting) / FMath::Max(PerFigure, 1.0f)), 2, 18);
		int32 There = 0, Home = -1;
		for (const int32 I : S.Crowd)
		{
			if (!Agents.IsValidIndex(I) || Agents[I].Role != ERole::Passenger) { continue; }
			const FAgent& A = Agents[I];
			if (A.Stage == Waiting || A.Stage == Pacing || A.Stage == ToPlatform || A.Stage == OutOfDoor || A.Stage == BackToPlace) { ++There; }
			else if (A.Stage == Indoors && (Home < 0 || A.Timer < Agents[Home].Timer)) { Home = I; }
		}
		if (There >= Target) { continue; }
		if (Home >= 0) { FAgent& A = Agents[Home]; A.Timer = FMath::Min(A.Timer, Range(A.Rng, 0.5, 4.0)); continue; }
		if (S.Crowd.Num() >= 40 || S.Crowd.Num() == 0) { continue; }
		// Somebody new, like one of those who wait here, from a door near the station.
		const FAgent Like = Agents[S.Crowd[(S.Crowd.Num() * 7 + Si) % S.Crowd.Num()]];
		FAgent A;
		A.Seed = Like.Seed * 2891336453u + uint32(S.Crowd.Num()) * 747796405u + 101u;
		A.Rng = A.Seed | 1u;
		A.Kind = Like.Kind;
		A.Placed = Like.Placed;
		A.Scale = float(Range(A.Rng, 0.96, 1.04));
		A.Role = ERole::Passenger;
		A.Group = Si;
		A.Home = Pl.At(Range(A.Rng, FMath::Min(9.5, Pl.Length * 0.5), FMath::Max(Pl.Length - 9.5, Pl.Length * 0.5)), Range(A.Rng, 2.3, 3.7));
		A.HomeYaw = YawOf(-Pl.Side);
		A.Cruise = Range(A.Rng, 1.1, 1.4);
		A.Now.Pos = Pl.At(Pl.Length * 0.5, 3.0);
		const int32 Door = PickDoor(A, false);
		if (Door < 0) { continue; }
		A.Door = Door;
		A.Slot = Render.Add(A.Kind, A.Seed);
		A.Now.Pos = World.Doors[Door].In;
		A.Now.Z = World.SurfaceZ(A.Now.Pos.X, A.Now.Pos.Y);
		A.Now.Yaw = World.Doors[Door].YawOut;
		A.Now.bHidden = true;
		const FWbLifeKind& K = Render.Kind(A.Kind);
		A.Now.Anim.Play(K.Resolve(EWbClip::Idle), 0.0);
		A.Was = A.Now;
		A.Stage = Indoors;
		A.Timer = Range(A.Rng, 0.5, 4.0);
		A.Target = -1;
		const int32 Index = Agents.Add(MoveTemp(A));
		S.Places.Add(Agents[Index].Home);
		S.PlaceOf.Add(-1);
		S.Crowd.Add(Index);
	}
}
// <<< rail

void AWbLife::StepStations(double Dt)
{
	TopUpCrowds(Dt);   // rail (building)
	for (FStation& S : Stations)
	{
		const FWbLifePlatform& Pl = World.Platforms[S.Platform];
		const FTrainNow* Here = nullptr;
		if (bTrainsKnown)
		{
			for (const FTrainNow& T : Trains)
			{
				if (T.State != Dwelling) { continue; }
				for (const FTrainNow::FVehicle& V : T.Vehicles)
				{
					const FVector2D R = FVector2D(V.Pos.X, V.Pos.Y) - Pl.Start;
					const double Along = FVector2D::DotProduct(R, Pl.Along), Across = FVector2D::DotProduct(R, Pl.Side);
					if (FMath::Abs(Across) < 1.0 && Along > 0.0 && Along < Pl.Length) { Here = &T; break; }
				}
				if (Here) { break; }
			}
		}
		if (!Here)
		{
			if (S.Train != 0)
			{
				UE_LOG(LogWb, Display, TEXT("LogWb: life: platform %d: the train has gone: %d boarded of %d who meant to, %d got down"), S.Platform, S.Boarded, S.Meant, S.Alighted);
				S.Train = 0; S.Stood = 0.0; S.bGoing = true;
			}
			else { S.Stood += Dt; if (S.Stood > 6.0) { S.bGoing = false; } }
			S.LeavesIn = -1.0;
			continue;
		}
		// (A train's id may be 0: the station keeps id + 1, and 0 for none.)
		if (S.Train != Here->Id + 1)
		{
			S.Train = Here->Id + 1;
			S.Stood = 0.0;
			S.bGoing = false;
			++S.Arrivals;
			S.Boarded = S.Alighted = S.Meant = 0;
			S.DoorsOnPlatform.Reset();
			S.DoorsInTrain.Reset();
			double LastAlong = -1.0;
			for (const FTrainNow::FVehicle& V : Here->Vehicles)
			{
				const FVector2D C(V.Pos.X, V.Pos.Y), F(V.Fwd.X, V.Fwd.Y);
				const double Mid = FVector2D::DotProduct(C - Pl.Start, Pl.Along);
				if (Mid > 0.0 && Mid < Pl.Length) { LastAlong = Mid; S.Van = Pl.At(Mid, 2.9); }
				if (!V.bCoach) { continue; }
				// A compartment coach has a door to every compartment: the sidecar's door_* anchors where it has them
				// (either side: only how far along counts), a door every two metres between the ends otherwise.
				TArray<double> Doors;
				if (const FWbAssetInfo* Info = FWbAssets::Get().Find(V.Asset))
				{
					for (const auto& Anchor : Info->Anchors) { if (Anchor.Key.ToString().StartsWith(TEXT("door"))) { Doors.AddUnique(FMath::RoundToDouble(Anchor.Value.Y * 20.0) / 20.0); } }
				}
				if (Doors.Num() == 0) { for (double Y = -(V.Length * 0.5 - 1.7); Y <= V.Length * 0.5 - 1.69; Y += 2.0) { Doors.Add(Y); } }
				for (const double Y : Doors)
				{
					const double Along = FVector2D::DotProduct(C - F * Y - Pl.Start, Pl.Along);       // the asset's +Y is its rear
					if (Along < 1.0 || Along > Pl.Length - 1.0) { continue; }
					S.DoorsOnPlatform.Add(Pl.At(Along, StandAcross));
					S.DoorsInTrain.Add(Pl.At(Along, CoachSide));
				}
			}
			S.DoorTakers.Init(0, S.DoorsOnPlatform.Num());
			S.DoorBusy.Init(-1, S.DoorsOnPlatform.Num());
			// When it leaves, if its line says how long it stands.
			S.LeavesIn = -1.0;
			if (Rail)
			{
				if (const std::shared_ptr<const wb::Snapshot> Snap = Rail->Snapshot(); Snap && Snap->map)
				{
					for (const wb::present::TrainView& View : Snap->trains)
					{
						if (View.id != Here->Id) { continue; }
						for (const wb::LineView& Line : Snap->map->lines)
						{
							if (Line.id != View.line) { continue; }
							for (const wb::LineStop& Stop : Line.stops) { if (Stop.station == View.station) { S.LeavesIn = double(Stop.dwell_ticks) / 30.0; } }
						}
					}
				}
			}
		}
		S.Stood += Dt;
		if (S.LeavesIn >= 0.0) { S.LeavesIn = FMath::Max(S.LeavesIn - Dt, 0.0); }
	}
}

// Waits and paces; boards when a train stands at the platform; comes off the next one, walks out into the
// village and in at a door; and after a while sets out for the station again.
void AWbLife::StepPassenger(FAgent& A, int32 Index, double Dt)
{
	if (!Stations.IsValidIndex(A.Group)) { StepIdler(A, Index, Dt); return; }
	FStation& S = Stations[A.Group];
	const FWbLifePlatform& Pl = World.Platforms[S.Platform];
	const double FaceTrack = YawOf(-Pl.Side);
	const bool bDoorsOpen = S.Train != 0 && S.Stood > 1.0 && (S.LeavesIn < 0.0 || S.LeavesIn > 3.0) && S.DoorsOnPlatform.Num() > 0;
	const auto TakePlace = [&]() -> bool
	{
		TArray<int32, TInlineAllocator<64>> FreePlaces;
		for (int32 I = 0; I < S.PlaceOf.Num(); ++I) { if (S.PlaceOf[I] < 0) { FreePlaces.Add(I); } }
		if (FreePlaces.Num() == 0) { return false; }
		A.Target = FreePlaces[FMath::Min(int32(Rand01(A.Rng) * FreePlaces.Num()), FreePlaces.Num() - 1)];
		S.PlaceOf[A.Target] = Index;
		return true;
	};
	const auto LeavePlace = [&]() { if (S.PlaceOf.IsValidIndex(A.Target) && S.PlaceOf[A.Target] == Index) { S.PlaceOf[A.Target] = -1; } A.Target = -1; };
	const auto GoBack = [&]()
	{
		if (!S.Places.IsValidIndex(A.Target) && !TakePlace()) { StopAt(A, 10.0, EWbClip::Idle); A.Stage = Waiting; return; }
		const FVector2D Place = S.Places[A.Target];
		if (World.Clear(A.Now.Pos, Place)) { GoStraight(A, Place); A.Stage = BackToPlace; }
		else if (GoTo(A, Place)) { A.Stage = BackToPlace; }
		else { StopAt(A, 10.0, EWbClip::Idle); A.Stage = Waiting; }
	};
	const auto OutToVillage = [&]() -> bool
	{
		const int32 Door = PickDoor(A, false);
		if (Door < 0 || !GoTo(A, World.Doors[Door].Out)) { return false; }
		A.Door = Door;
		A.Stage = ToVillage;
		A.Patience = 500.0;
		return true;
	};
	switch (A.Stage)
	{
	case Waiting:
	{
		if (bDoorsOpen && A.Serial != S.Arrivals)
		{
			A.Serial = S.Arrivals;       // decide once per train
			// Most are here for this train; a few are waiting for somebody, or for the next.
			if (Rand01(A.Rng) < 0.78f) { A.Patience = Range(A.Rng, 0.1, 3.0); A.Door = -2; ++S.Meant; }
		}
		if (A.Door == -2)
		{
			A.Patience -= Dt;
			if (!bDoorsOpen) { A.Door = -1; }
			else if (A.Patience <= 0.0)
			{
				// The nearest door, with a nudge so that not everybody picks the same one.
				int32 Best = 0;
				double BestD = 1e9;
				for (int32 D = 0; D < S.DoorsOnPlatform.Num(); ++D)
				{
					// The nearest door that is not already spoken for: one or two to a door, never a crowd at one.
					const double Dist = FVector2D::Distance(S.DoorsOnPlatform[D], A.Now.Pos) + (S.DoorTakers[D] >= 2 ? 100.0 : S.DoorTakers[D] * 2.5);
					if (Dist < BestD) { BestD = Dist; Best = D; }
				}
				const FVector2D Stand = S.DoorsOnPlatform[Best] + Pl.Side * (S.DoorTakers[Best] * 0.75);       // the second stands behind the first
				bool bGo = false;
				if (World.Clear(A.Now.Pos, Stand)) { GoStraight(A, Stand); bGo = true; }
				else { bGo = GoTo(A, Stand); }
				if (bGo) { A.Door = Best; ++S.DoorTakers[Best]; A.Visitor = -1; LeavePlace(); A.Stage = ToCoach; return; }
				A.Patience = 1.0;       // no way through just now: try again in a moment
			}
		}
		if (!Stand(A, Dt)) { return; }
		const float R = Rand01(A.Rng);
		if (S.Train == 0 && R < 0.12f && S.Arrivals == 0 && Clock > 20.0)
		{
			// No train in sight: somebody gives it up for now and goes back into the village.
			if (OutToVillage()) { LeavePlace(); return; }
		}
		if (R < 0.45f)
		{
			// A turn along the platform and back.
			const double Along = FVector2D::DotProduct(A.Now.Pos - Pl.Start, Pl.Along), Across = FVector2D::DotProduct(A.Now.Pos - Pl.Start, Pl.Side);
			const FVector2D To = Pl.At(FMath::Clamp(Along + Range(A.Rng, -5.0, 5.0), 1.0, Pl.Length - 1.0), FMath::Clamp(Across + Range(A.Rng, -0.4, 0.4), 2.1, 3.6));
			if (FVector2D::Distance(To, A.Now.Pos) > 1.2 && World.Clear(A.Now.Pos, To)) { GoStraight(A, To); A.Stage = Pacing; return; }
		}
		StopAt(A, Range(A.Rng, 6.0, 30.0), Rand01(A.Rng) < 0.25f ? EWbClip::Talk : EWbClip::Idle, true, Rand01(A.Rng) < 0.7f ? FaceTrack : A.HomeYaw);
		return;
	}
	case Pacing:
		if (bDoorsOpen && A.Serial != S.Arrivals) { A.Stage = Waiting; StopAt(A, 0.5, EWbClip::Idle); return; }
		if (A.Do == EDo::Walk)
		{
			if (Walk(A, Dt))
			{
				// Stands a moment at the far end of its turn, then back to its place.
				if (S.Places.IsValidIndex(A.Target) && FVector2D::Distance(A.Now.Pos, S.Places[A.Target]) > 0.6) { StopAt(A, Range(A.Rng, 2.0, 9.0), EWbClip::Idle, true, FaceTrack); }
				else { A.Stage = Waiting; StopAt(A, Range(A.Rng, 6.0, 30.0), EWbClip::Idle, true, FaceTrack); }
			}
		}
		else if (Stand(A, Dt)) { GoBack(); }
		return;
	case ToCoach:
		if (S.Train == 0 || (S.LeavesIn >= 0.0 && S.LeavesIn < 1.2)) { A.Door = -1; GoBack(); return; }      // too late: it is going
		if (Walk(A, Dt) && S.DoorsInTrain.IsValidIndex(A.Door)) { StopAt(A, 0.3, EWbClip::Idle, true, FaceTrack); A.Stage = AtTheStep; }
		return;
	case AtTheStep:
		if (S.Train == 0 || !S.DoorBusy.IsValidIndex(A.Door)) { A.Door = -1; GoBack(); return; }
		if (A.Visitor != 1)
		{
			// One at a time through a door: whoever is second waits behind.
			if (S.DoorBusy[A.Door] < 0)
			{
				S.DoorBusy[A.Door] = Index;
				A.Visitor = 1;
				if (Render.Kind(A.Kind).Has(EWbClip::StepUp)) { GoStraight(A, S.DoorsInTrain[A.Door] + Pl.Side * (StepAcross - CoachSide)); }
				else { GoStraight(A, S.DoorsInTrain[A.Door]); A.Stage = Boarding; }
				return;
			}
			Stand(A, Dt);
			A.Timer = FMath::Max(A.Timer, 0.3);
			return;
		}
		if (A.Do == EDo::Walk) { if (Walk(A, Dt)) { StopAt(A, 0.35, EWbClip::Idle, true, FaceTrack); } return; }
		if (Stand(A, Dt))
		{
			const FWbLifeKind& K = Render.Kind(A.Kind);
			A.Now.Yaw = FaceTrack;
			PlayClip(A, EWbClip::StepUp, true);
			A.Timer = K.Get(EWbClip::StepUp)->Seconds(K.Fps);
			A.Stage = UpTheStep;
		}
		return;
	case UpTheStep:
	{
		const FWbLifeKind& K = Render.Kind(A.Kind);
		A.Now.Anim.Advance(Dt * K.Fps, Dt * K.Fps, Dt, 0.15);
		A.Timer -= Dt;
		if (A.Timer <= 0.03 || S.Train == 0)
		{
			A.Now.bHidden = true;
			A.Speed = 0.0;
			A.Stage = Aboard;
			A.Serial = S.Arrivals;
			if (S.DoorBusy.IsValidIndex(A.Door) && S.DoorBusy[A.Door] == Index) { S.DoorBusy[A.Door] = -1; }
			A.Visitor = -1;
			A.Door = -1;
			++S.Boarded;
		}
		return;
	}
	case Boarding:
		if (S.Train == 0 && A.Do == EDo::Walk && A.PathAt < A.Path.Num()) { A.Door = -1; GoBack(); return; }      // it went without him
		if (Walk(A, Dt) || S.Train == 0)
		{
			A.MoveClip = EWbClip::Walk;
			A.Now.bHidden = true;
			A.Speed = 0.0;
			A.Stage = Aboard;
			A.Serial = S.Arrivals;
			if (S.DoorBusy.IsValidIndex(A.Door) && S.DoorBusy[A.Door] == Index) { S.DoorBusy[A.Door] = -1; }
			A.Visitor = -1;
			A.Door = -1;
		}
		return;
	case Aboard:
		// Comes off the next train to stop here.
		if (S.Train != 0 && A.Serial != S.Arrivals && S.DoorsInTrain.Num() > 0)
		{
			if (A.Door < 0)
			{
				for (int32 Try = 0; Try < 8; ++Try)
				{
					A.Door = FMath::Min(int32(Rand01(A.Rng) * S.DoorsInTrain.Num()), S.DoorsInTrain.Num() - 1);
					if (S.DoorTakers[A.Door] == 0) { break; }
				}
				++S.DoorTakers[A.Door];
				A.Patience = Range(A.Rng, 1.0, 7.0);
			}
			A.Patience -= Dt;
			if (A.Patience <= 0.0 && S.Stood > 2.0 && (S.LeavesIn < 0.0 || S.LeavesIn > 4.0))
			{
				A.Serial = S.Arrivals;
				++S.Alighted;
				A.Now.bHidden = false;
				A.Now.Pos = S.DoorsInTrain[A.Door] + Pl.Side * 0.3;       // in the doorway
				A.Now.Yaw = YawOf(Pl.Side);
				PlayClip(A, EWbClip::Walk);
				A.Now.Z = World.SurfaceZ(S.DoorsOnPlatform[A.Door].X, S.DoorsOnPlatform[A.Door].Y);
				A.bJumped = true;
				GoStraight(A, S.DoorsOnPlatform[A.Door] + Pl.Side * Range(A.Rng, 0.2, 0.9) + Pl.Along * Range(A.Rng, -0.6, 0.6));
				A.Stage = GettingDown;
			}
		}
		return;
	case GettingDown:
		if (Walk(A, Dt))
		{
			A.Door = -1;
			if (!OutToVillage()) { A.Target = -1; GoBack(); }
		}
		return;
	case BackToPlace:
		if (Walk(A, Dt)) { A.Stage = Waiting; StopAt(A, Range(A.Rng, 6.0, 30.0), EWbClip::Idle, true, FaceTrack); }
		return;
	case ToVillage:
		A.Patience -= Dt;
		if (Walk(A, Dt) || (A.Patience <= 0.0 && A.LinkAt < 0))
		{
			if (World.Doors.IsValidIndex(A.Door) && FVector2D::Distance(A.Now.Pos, World.Doors[A.Door].Out) < 2.0) { GoStraight(A, World.Doors[A.Door].In); A.Stage = InAtDoor; }
			else { A.Timer = 0.0; A.Now.bHidden = false; A.Stage = OutOfDoor; A.Door = -1; }
		}
		return;
	case InAtDoor:
		if (Walk(A, Dt)) { A.Now.bHidden = true; A.Speed = 0.0; A.Timer = Range(A.Rng, 25.0, 100.0); A.Stage = Indoors; }
		return;
	case Indoors:
		A.Timer -= Dt;
		if (A.Timer > 0.0) { return; }
		// Time for the train: is there room on the platform?
		if (!TakePlace()) { A.Timer = 15.0; return; }
		if (World.Doors.IsValidIndex(A.Door))
		{
			const FWbLifeDoor& D = World.Doors[A.Door];
			A.Now.bHidden = false;
			A.Now.Pos = D.In;
			A.Now.Yaw = D.YawOut;
			A.Now.Z = World.SurfaceZ(D.In.X, D.In.Y);
			A.bJumped = true;
			GoStraight(A, D.Out);
		}
		A.Stage = OutOfDoor;
		return;
	case OutOfDoor:
		// (Standing: it found no way or no room a moment ago, and waits before it tries again.)
		if (A.Do == EDo::Stand) { if (!Stand(A, Dt)) { return; } }
		else if (A.Path.Num() > 0 && !Walk(A, Dt)) { return; }
		if (!S.Places.IsValidIndex(A.Target) && !TakePlace()) { StopAt(A, 8.0, EWbClip::Idle); return; }
		if (GoTo(A, S.Places[A.Target])) { A.Stage = ToPlatform; A.Patience = 600.0; }
		else { LeavePlace(); StopAt(A, 12.0, EWbClip::Idle); }
		return;
	case ToPlatform:
		A.Patience -= Dt;
		if (Walk(A, Dt)) { A.Stage = Waiting; StopAt(A, Range(A.Rng, 6.0, 30.0), EWbClip::Idle, true, FaceTrack); }
		else if (A.Patience <= 0.0 && A.LinkAt < 0) { A.Patience = 600.0; if (!GoTo(A, S.Places[A.Target])) { LeavePlace(); A.Stage = OutOfDoor; A.Path.Reset(); } }
		return;
	default:
		A.Stage = Waiting;
		return;
	}
}

// The porter wheels his trolley along the train to the van while it stands, and back when it has gone.
void AWbLife::StepPorter(FAgent& A, int32 Index, double Dt)
{
	if (!Stations.IsValidIndex(A.Group)) { StepIdler(A, Index, Dt); return; }
	FStation& S = Stations[A.Group];
	const FWbLifePlatform& Pl = World.Platforms[S.Platform];
	// (His sack truck is part of his figure and turns its wheel in the push clip: there is nothing else to move.)
	FAgent* Trolley = nullptr;
	const auto Wheel = [&]()
	{
		// The trolley goes before him, where his hands are.
		if (!Trolley) { return; }
		Trolley->Now.Pos = A.Now.Pos + Heading(A.Now.Yaw) * 1.25;
		Trolley->Now.Yaw = A.Now.Yaw;
		Trolley->Now.Z = World.SurfaceZ(Trolley->Now.Pos.X, Trolley->Now.Pos.Y);
	};
	const auto Push = [&](const FVector2D& To, uint8 Next)
	{
		A.MoveClip = Render.Kind(A.Kind).Has(EWbClip::Push) ? EWbClip::Push : EWbClip::Walk;
		// He keeps to the back of the platform, clear of the crowd at the edge.
		const double Along = FVector2D::DotProduct(To - Pl.Start, Pl.Along);
		GoStraight(A, Pl.At(FMath::Clamp(Along, 1.5, Pl.Length - 1.5), 3.35));
		A.Stage = Next;
	};
	switch (A.Stage)
	{
	case 0:      // at his post
		Stand(A, Dt);
		if (S.Train != 0 && S.Stood > 2.5 && bTrainsKnown)
		{
			if (Trolley)
			{
				// Round to the handle first.
				const FVector2D Dir = (S.Van - Trolley->Now.Pos).GetSafeNormal();
				GoStraight(A, Trolley->Now.Pos - FVector2D(FVector2D::DotProduct(Dir, Pl.Along) >= 0.0 ? Pl.Along : -Pl.Along) * 1.25);
				A.Stage = 1;
			}
			else { Push(S.Van, 2); }
		}
		break;
	case 1:
		if (Walk(A, Dt)) { A.Now.Yaw = Trolley ? YawOf(Trolley->Now.Pos - A.Now.Pos) : A.Now.Yaw; Push(S.Van, 2); }
		break;
	case 2:      // to the van
		if (Walk(A, Dt)) { StopAt(A, 1.0, EWbClip::Idle); A.Stage = 3; }
		Wheel();
		break;
	case 3:      // by the van while the train stands
		Stand(A, Dt);
		if (S.Train == 0 && S.Stood > 3.0) { A.Now.Yaw = WrapPi(A.Now.Yaw); Push(A.Home, 4); }
		break;
	case 4:      // back: he turns the trolley round and wheels it home
		if (Walk(A, Dt)) { A.MoveClip = EWbClip::Walk; StopAt(A, 1.0, EWbClip::Idle, true, A.HomeYaw); A.Stage = 0; }
		Wheel();
		break;
	default:
		A.Stage = 0;
		break;
	}
}

// The guard: at his place by the train, and his flag up when it is about to start.
void AWbLife::StepGuard(FAgent& A, int32 Index, double Dt)
{
	if (!Stations.IsValidIndex(A.Group)) { StepIdler(A, Index, Dt); return; }
	const FStation& S = Stations[A.Group];
	const FWbLifePlatform& Pl = World.Platforms[S.Platform];
	const bool bFlag = S.Train != 0 && bTrainsKnown && ((S.LeavesIn >= 0.0 && S.LeavesIn < 6.5) || (S.LeavesIn < 0.0 && S.Stood > 18.0));
	A.StandClip = (bFlag || (S.bGoing && S.Stood < 3.0)) ? EWbClip::Wave : EWbClip::Idle;
	A.bFace = true;
	A.FaceYaw = S.Train != 0 ? YawOf(-Pl.Side) : A.HomeYaw;
	Stand(A, Dt);
}

// A cart belongs to the horse that stands at its hitch. The horse walks the roads between the places the
// map parks carts and the yards of the farms; the cart follows its hitch as a cart does, wheels turning.
void AWbLife::BuildCarts()
{
	const FWbMapData& Map = Terrain->GetLand().GetMap();
	FWbAssets& Assets = FWbAssets::Get();
	for (const FWbMapObject& O : Map.Objects)
	{
		const FString Id = O.Asset.ToString();
		if (!Id.Contains(TEXT("cart_hay")) && !Id.Contains(TEXT("wagon_delivery")) && !Id.Contains(TEXT("carriage"))) { continue; }
		CartStops.Add(O.Pos);
		CartStopYaw.Add(FMath::DegreesToRadians(double(O.Bearing)));
	}
	for (const FWbLifeDoor& D : World.Doors)
	{
		if (D.Kind == 7 || D.Kind == 5) { CartStops.Add(D.Out + Heading(D.YawOut) * 3.0); CartStopYaw.Add(D.YawOut + UE_DOUBLE_HALF_PI); }
	}
	int32 Drawn = 0, NoHorse = 0, NoWalk = 0, NoRoom = 0;
	for (int32 C = 0; C < Carts.Num(); ++C)
	{
		FCart& Cart = Carts[C];
		const FVector2D HitchAt = FWbLifeWorld::ObjectToMap(Cart.Park, FMath::RadiansToDegrees(Cart.ParkYaw), FVector2D(Cart.Hitch.X, Cart.Hitch.Y));
		double Best = 2.0 * 2.0;
		for (int32 I = 0; I < Agents.Num(); ++I)
		{
			const FAgent& A = Agents[I];
			const double D = FVector2D::DistSquared(A.Home, HitchAt);
			if ((A.Role == ERole::Tethered || A.Role == ERole::Herd) && A.Placed.ToString().Contains(TEXT("horse")) && D < Best) { Best = D; Cart.Horse = I; }
		}
		if (Cart.Horse < 0) { ++NoHorse; continue; }
		// The carter rides when there is a seat and a figure that sits on it (its origin is seat_height below the seat).
		if (const FWbAssetInfo* Driver = Assets.Find(TEXT("person_driver_a")); Driver && Driver->Sidecar.IsValid() && Cart.Seat.Z > 0.1)
		{
			double SeatHeight = 0.46;
			Driver->Sidecar->TryGetNumberField(TEXT("seat_height"), SeatHeight);
			Cart.Seat.Z -= SeatHeight;
			Cart.bRider = true;
		}
		FAgent& H = Agents[Cart.Horse];
		if (!Render.Kind(H.Kind).Has(EWbClip::Walk)) { ++NoWalk; Cart.Horse = -1; continue; }
		// The horse stands between the shafts: the place is its own, whatever stands about it.
		FVector2D Stand = H.Home;
		if (!World.NearestFree(Stand, 3.0)) { ++NoRoom; Cart.Horse = -1; continue; }
		H.Role = ERole::Draught;
		H.Group = C;
		H.Side = 0.0f;
		H.Cruise = FMath::Max(double(Render.Kind(H.Kind).NaturalSpeed(EWbClip::Walk)), 0.4) * 0.9;
		StopAt(H, Range(H.Rng, 10.0, 120.0), EWbClip::Idle);
		for (int32 I = 0; I < Agents.Num(); ++I)
		{
			FAgent& A = Agents[I];
			if (A.Role == ERole::Stand && FVector2D::DistSquared(A.Home, H.Home) < 2.4 * 2.4 && A.Placed.ToString().StartsWith(TEXT("person_")))
			{
				Cart.Carter = I;
				if (Cart.bRider && Recast(A, TEXT("person_driver_a")))
				{
					// Up on the seat with the reins.
					A.Role = ERole::Rider;
					A.StandClip = EWbClip::Sit;
				}
				else if (Render.Kind(A.Kind).Has(EWbClip::Walk))
				{
					Cart.bRider = false;
					A.Role = ERole::Walker;
					A.Stage = 9;         // walks at the horse's head
					A.Partner = Cart.Horse;
				}
				else { Cart.Carter = -1; Cart.bRider = false; continue; }
				break;
			}
		}
		for (int32 S = 0; S < CartStops.Num(); ++S) { if (FVector2D::DistSquared(CartStops[S], Cart.Park) < 1.0) { Cart.Stop = S; } }
		++Drawn;
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: life: carts: %d, of which %d have a horse to draw them (%d have no horse at the hitch, %d a horse that cannot walk yet, %d no room); %d places a cart can stand"),
		Carts.Num(), Drawn, NoHorse, NoWalk, NoRoom, CartStops.Num());
}

void AWbLife::StepCart(FAgent& H, int32 CartIndex, double Dt)
{
	FCart& Cart = Carts[CartIndex];
	const FVector2D Before = H.Now.Pos;
	if (H.Do == EDo::Walk)
	{
		H.Patience -= Dt;
		// Held up for more than a few seconds: another way round whoever stands there.
		if (H.Held > 4.0 && H.Path.Num() > 0) { const FVector2D To = H.Path.Last().P; H.Held = 0.0; GoTo(H, To, true); }
		if (Walk(H, Dt) || H.Patience <= 0.0) { StopAt(H, Range(H.Rng, 40.0, 150.0), EWbClip::Idle); }
	}
	else if (Stand(H, Dt))
	{
		// On to another place where a cart can stand, if one is free.
		for (int32 Try = 0; Try < 4; ++Try)
		{
			const int32 S = FMath::Min(int32(Rand01(H.Rng) * CartStops.Num()), CartStops.Num() - 1);
			bool bTaken = S == Cart.Stop || FVector2D::Distance(CartStops[S], H.Now.Pos) < 30.0;
			for (const FCart& Other : Carts) { if (Other.Stop == S) { bTaken = true; } }
			if (bTaken) { continue; }
			// The horse stops where the cart behind it comes to stand on the place.
			const FVector2D To = CartStops[S] + Heading(CartStopYaw[S]) * FMath::Abs(Cart.Hitch.Y);
			if (GoTo(H, To, true)) { Cart.Stop = S; H.Patience = 900.0; break; }
		}
		if (H.Do != EDo::Walk) { StopAt(H, Range(H.Rng, 20.0, 60.0), EWbClip::Idle); }
	}
	// The cart: its axle follows the hitch at a fixed length, as any drawn thing does.
	const FVector2D Fwd = Heading(Cart.Yaw);
	const double AxleBack = FMath::Abs(Cart.Hitch.Y) + (Cart.WheelAt.Num() ? Cart.WheelAt.Last().Y : 0.0);     // hitch to the (rear) axle
	const FVector2D Axle = Cart.Pos - Fwd * (Cart.WheelAt.Num() ? Cart.WheelAt.Last().Y : 0.0);
	const FVector2D ToHitch = H.Now.Pos - Axle;
	const double Len = ToHitch.Size();
	if (Len > 1e-3 && FVector2D::DistSquared(Before, H.Now.Pos) > 1e-10)
	{
		const FVector2D Dir = ToHitch / Len;
		const FVector2D NewAxle = H.Now.Pos - Dir * AxleBack;
		Cart.Rolled += FVector2D::DotProduct(NewAxle - Axle, Dir);
		Cart.Yaw = YawOf(Dir);
		Cart.Pos = NewAxle + Dir * (Cart.WheelAt.Num() ? Cart.WheelAt.Last().Y : 0.0);
		Cart.Z = World.SurfaceZ(Cart.Pos.X, Cart.Pos.Y);
	}
	if (Cart.bRider && Agents.IsValidIndex(Cart.Carter))
	{
		FAgent& R = Agents[Cart.Carter];
		const FWbLifeKind& K = Render.Kind(R.Kind);
		R.Now.Pos = FWbLifeWorld::ObjectToMap(Cart.Pos, FMath::RadiansToDegrees(Cart.Yaw), FVector2D(Cart.Seat.X, Cart.Seat.Y));
		R.Now.Z = Cart.Z + Cart.Seat.Z;
		R.Now.Yaw = Cart.Yaw;
		PlayClip(R, H.Speed > 0.05 ? EWbClip::Drive : EWbClip::Sit);
		R.Now.Anim.Advance(Dt * K.Fps, Dt * K.Fps, Dt);
	}
}
