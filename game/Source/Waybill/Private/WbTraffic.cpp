#include "WbTraffic.h"

#include "WbRailSim.h"   // the core's road busy-ness, through the core module
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbWeather.h"
#include "WbMapData.h"
#include "WbRailAssets.h"
#include "WbTerrain.h"
#include "WbTrainRender.h"
#include "WbTune.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Dom/JsonObject.h"
#include "wb/map.h"

using namespace WbRoad;

namespace
{
	constexpr double StepSeconds = 0.1;

	float Rand01(uint32& Rng)
	{
		Rng ^= Rng << 13; Rng ^= Rng >> 17; Rng ^= Rng << 5;
		return float(Rng & 0xFFFFFF) / float(0x1000000);
	}
	/** How fast the road lets a vehicle go, metres a second: a lane, a street, a main road, an arterial. */
	double ClassSpeed(uint8 Class)
	{
		switch (Class) { case 1: return 6.5; case 2: return 9.0; case 3: return 13.9; default: return 22.0; }
	}
}

void FWbTraffic::Init(AActor* InOwner)
{
	Owner = InOwner;
	BuildKinds();
}

void FWbTraffic::BuildKinds()
{
	// The first set per era of the contract (docs/art/asset-contract.md, "Road vehicles"), with true sizes. A kind
	// whose art exists is drawn as itself; the others as a box of its size.
	const auto K = [this](const TCHAR* Id, double L, double W, double H, int32 From, int32 To, float Weight, double KmH, bool bBox, FLinearColor C)
	{
		FKind Kind;
		Kind.Asset = FName(Id);
		Kind.Length = L; Kind.Width = W; Kind.Height = H;
		Kind.From = From; Kind.To = To; Kind.Weight = Weight;
		Kind.MaxSpeed = KmH / 3.6;
		Kind.bBox = bBox;
		Kind.Colour = C;
		Kinds.Add(Kind);
	};
	Kinds.Reset();
	// The art of all four eras (63ac63c): a kind runs from a little before its model year to some decades after.
	K(TEXT("car_1908_a"), 3.9, 1.64, 1.72, 1900, 1930, 3.0f, 45.0, false, FLinearColor(0.35f, 0.12f, 0.10f));
	K(TEXT("lorry_1905_steam_a"), 6.05, 2.2, 3.3, 1900, 1934, 1.0f, 20.0, true, FLinearColor(0.20f, 0.26f, 0.18f));
	K(TEXT("bus_1910_a"), 6.55, 2.26, 3.27, 1905, 1932, 1.0f, 20.0, true, FLinearColor(0.45f, 0.10f, 0.08f));
	K(TEXT("car_1932_a"), 4.2, 1.6, 1.72, 1926, 1958, 3.0f, 90.0, false, FLinearColor(0.08f, 0.08f, 0.10f));
	K(TEXT("car_1936_a"), 4.4, 1.62, 1.62, 1932, 1962, 2.0f, 105.0, false, FLinearColor(0.12f, 0.18f, 0.28f));
	K(TEXT("van_1935_a"), 4.56, 1.8, 2.08, 1930, 1962, 1.0f, 80.0, true, FLinearColor(0.30f, 0.22f, 0.12f));
	K(TEXT("lorry_1932_a"), 6.7, 2.18, 2.55, 1926, 1964, 1.0f, 50.0, true, FLinearColor(0.15f, 0.22f, 0.15f));
	K(TEXT("bus_1932_dd_a"), 8.57, 2.47, 4.38, 1926, 1962, 0.6f, 64.0, true, FLinearColor(0.55f, 0.08f, 0.06f));
	K(TEXT("car_1965_a"), 3.7, 1.5, 1.4, 1956, 1988, 3.0f, 115.0, false, FLinearColor(0.70f, 0.66f, 0.55f));
	K(TEXT("car_1972_a"), 4.2, 1.65, 1.4, 1968, 1994, 3.0f, 140.0, false, FLinearColor(0.25f, 0.35f, 0.40f));
	K(TEXT("car_1972_b"), 4.4, 1.7, 1.45, 1968, 1994, 2.0f, 140.0, false, FLinearColor(0.50f, 0.20f, 0.12f));
	K(TEXT("van_1968_a"), 4.5, 1.9, 2.1, 1962, 1992, 1.0f, 100.0, true, FLinearColor(0.75f, 0.75f, 0.72f));
	K(TEXT("lorry_1972_artic_a"), 15.0, 2.5, 3.9, 1964, 1998, 0.5f, 80.0, true, FLinearColor(0.20f, 0.30f, 0.45f));
	K(TEXT("bus_1958_dd_a"), 9.0, 2.5, 4.3, 1955, 1985, 0.4f, 70.0, true, FLinearColor(0.60f, 0.08f, 0.06f));
	K(TEXT("bus_1970_dd_a"), 9.7, 2.5, 4.4, 1966, 2000, 0.4f, 75.0, true, FLinearColor(0.60f, 0.08f, 0.06f));
	K(TEXT("car_1995_a"), 4.06, 1.9, 1.44, 1990, 2045, 3.0f, 170.0, false, FLinearColor(0.55f, 0.57f, 0.60f));
	K(TEXT("car_2012_a"), 4.53, 2.03, 1.65, 2008, 2100, 3.0f, 190.0, false, FLinearColor(0.12f, 0.12f, 0.13f));
	K(TEXT("van_2000_a"), 5.98, 2.28, 2.5, 1996, 2100, 1.0f, 150.0, true, FLinearColor(0.85f, 0.85f, 0.85f));
	K(TEXT("lorry_2000_artic_a"), 16.0, 2.55, 3.95, 1996, 2100, 0.5f, 90.0, true, FLinearColor(0.80f, 0.80f, 0.78f));
	K(TEXT("bus_2000_a"), 12.1, 2.55, 3.05, 1998, 2100, 0.5f, 85.0, true, FLinearColor(0.15f, 0.35f, 0.25f));
	K(TEXT("pod_2045_a"), 3.48, 1.72, 1.7, 2038, 2100, 2.0f, 60.0, false, FLinearColor(0.92f, 0.92f, 0.90f));
	Drawn.SetNum(Kinds.Num());
	// The art where it is imported: its own numbers, wheels, paint and trailer (docs/art/asset-contract.md, "Road vehicles").
	const auto Srgb = [](uint8 R, uint8 G, uint8 B) { return FLinearColor::FromSRGBColor(FColor(R, G, B)); };
	const TArray<FLinearColor> CarPalette = { Srgb(225, 222, 212), Srgb(196, 178, 140), Srgb(190, 145, 40), Srgb(205, 95, 30), Srgb(100, 65, 40),
		Srgb(125, 165, 200), Srgb(165, 30, 25), Srgb(105, 108, 55), Srgb(35, 45, 85) };
	const TArray<FLinearColor> BusPalette = { Srgb(160, 20, 15), Srgb(35, 65, 130), Srgb(185, 140, 35) };
	// Before the war: black, deep greens, maroons, dark blues, a brown, now and then a cream. From the nineties: silver,
	// greys, black, white, dark blue, a red, a bronze. The pods: pale.
	const TArray<FLinearColor> EarlyPalette = { Srgb(22, 22, 24), Srgb(22, 22, 24), Srgb(30, 50, 36), Srgb(86, 24, 28), Srgb(30, 38, 64), Srgb(62, 44, 30), Srgb(186, 176, 146) };
	const TArray<FLinearColor> LatePalette = { Srgb(172, 175, 180), Srgb(172, 175, 180), Srgb(78, 80, 84), Srgb(20, 20, 22), Srgb(224, 225, 222), Srgb(32, 46, 82), Srgb(148, 26, 26), Srgb(150, 122, 86) };
	const TArray<FLinearColor> PodPalette = { Srgb(230, 230, 226), Srgb(196, 198, 196), Srgb(204, 194, 172) };
	const auto Wheels = [](const FWbAssetInfo& Info, TArray<FKind::FWheel>& Out)
	{
		for (const FWbAssetPart& P : Info.Parts)
		{
			if (P.Kind != TEXT("wheel")) { continue; }
			FKind::FWheel W;
			W.Mesh = P.Mesh;
			W.At = P.At;
			double R = 0.4;
			if (P.Json.IsValid()) { P.Json->TryGetNumberField(TEXT("radius"), R); P.Json->TryGetBoolField(TEXT("steer"), W.bSteer); FString Side; W.bLeft = P.Json->TryGetStringField(TEXT("side"), Side) && Side == TEXT("left"); }
			W.Radius = FMath::Max(R, 0.1);
			Out.Add(W);
		}
	};
	const auto Vec = [](const TSharedPtr<FJsonObject>& J, const TCHAR* Field, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (J.IsValid() && J->TryGetArrayField(Field, A) && A->Num() >= 3) { Out = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber()); return true; }
		return false;
	};
	int32 WithArt = 0;
	for (FKind& Kind : Kinds)
	{
		Kind.Ahead = Kind.Behind = Kind.Length * 0.5;
		const FWbAssetInfo* Info = FWbAssets::Get().Find(Kind.Asset);
		if (!Info || !Info->Sidecar.IsValid()) { continue; }
		const TSharedPtr<FJsonObject>& J = Info->Sidecar;
		Kind.bArt = true;
		++WithArt;
		double V = 0.0;
		if (J->TryGetNumberField(TEXT("length"), V)) { Kind.Length = V; }
		if (J->TryGetNumberField(TEXT("width"), V)) { Kind.Width = V; }
		if (J->TryGetNumberField(TEXT("height"), V)) { Kind.Height = V; }
		if (J->TryGetNumberField(TEXT("wheelbase"), V)) { Kind.Wheelbase = V; }
		if (J->TryGetNumberField(TEXT("max_speed_kmh"), V)) { Kind.MaxSpeed = V / 3.6; }
		FString Slot;
		if (J->TryGetStringField(TEXT("paint_slot"), Slot)) { Kind.PaintSlot = FName(*Slot); }
		const FString Name = Kind.Asset.ToString();
		Kind.Palette = Name.StartsWith(TEXT("bus_")) ? BusPalette : Name.StartsWith(TEXT("pod_")) ? PodPalette
			: Kind.From < 1945 ? EarlyPalette : Kind.From >= 1988 ? LatePalette : CarPalette;
		Wheels(*Info, Kind.Wheels);
		for (const FWbAssetPart& P : Info->Parts) { if (P.Kind == TEXT("cargo")) { FKind::FWheel C; C.Mesh = P.Mesh; C.At = P.At; Kind.Cargo.Add(C); } }   // modes (engine C)
		Kind.Ahead = Kind.Behind = Kind.Length * 0.5;
		FString Trailer;
		if (J->TryGetStringField(TEXT("trailer"), Trailer) && Vec(J, TEXT("hitch"), Kind.Hitch))
		{
			if (const FWbAssetInfo* T = FWbAssets::Get().Find(FName(*Trailer)); T && T->Sidecar.IsValid() && Vec(T->Sidecar, TEXT("hitch"), Kind.Kingpin))
			{
				Kind.Trailer = FName(*Trailer);
				Wheels(*T, Kind.TrailerWheels);
				if (T->Sidecar->TryGetStringField(TEXT("paint_slot"), Slot)) { Kind.TrailerPaintSlot = FName(*Slot); }
				double TL = 10.0;
				T->Sidecar->TryGetNumberField(TEXT("length"), TL);
				// Behind the tractor's middle: to its hitch (asset +Y is the rear), then the trailer from its kingpin to its tail.
				Kind.Behind = FMath::Max(Kind.Behind, Kind.Hitch.Y + (TL * 0.5 - Kind.Kingpin.Y));
			}
		}
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: traffic: %d kinds of road vehicle, %d drawn as their art (the others as boxes of their size)"), Kinds.Num(), WithArt);
}

void FWbTraffic::Rebuild(const wb::Map& Rails, const FWbMapData& Map, TFunctionRef<bool(int32 X, int32 Y)> HasTrack)
{
	bBusyDirty = true;
	Net.Build(Rails, Map, HasTrack);
	OnTile.SetNum(Net.Tiles().Num());
	Cars.Reset();
	PopulatedFor = 0;
	bBuilt = true;
	StaticDirtyFrames = 3;
	int32 Crossings = 0;
	for (const FWbRoadTile& T : Net.Tiles()) { Crossings += T.bCrossing ? 1 : 0; }
	UE_LOG(LogWb, Display, TEXT("LogWb: traffic: the road net (%s): %d road tiles, %d level crossings"), Net.IsFromCore() ? TEXT("the simulation's roads") : TEXT("the map's lanes"), Net.Tiles().Num(), Crossings);
}

void FWbTraffic::FindTownTiles(FTown& Town) const
{
	const TArray<FWbRoadTile>& Tiles = Net.Tiles();
	Town.Tiles.Reset();
	Town.Kerbs.Reset();
	for (int32 I = 0; I < Tiles.Num(); ++I)
	{
		const FWbRoadTile& T = Tiles[I];
		// As the core counts a town's roads (docs/core/api.md 17.7): within its reach, and nearer to it than to any other.
		const double D = FVector2D::DistSquared(T.Centre(), Town.Centre);
		if (D > FMath::Square(Town.Radius)) { continue; }
		bool bOther = false;
		for (const FVector2D& C : TownCentres) { if (FVector2D::DistSquared(T.Centre(), C) < D - 1.0) { bOther = true; break; } }
		if (bOther) { continue; }
		Town.Tiles.Add(I);
		const bool bStraight = T.Edges == (1 | 4) || T.Edges == (2 | 8);
		if (bStraight && T.Class >= 2 && !T.bCrossing) { Town.Kerbs.Add(I); }
	}
}

void FWbTraffic::OnRoadsChanged(const wb::Map& Rails, const FWbMapData& Map, TFunctionRef<bool(int32 X, int32 Y)> HasTrack)
{
	bBusyDirty = true;
	// rail (chunks)
	if (!bBuilt) { return; }
	const double T0 = FPlatformTime::Seconds();
	TArray<FIntPoint> Where;
	Where.Reserve(Cars.Num());
	for (const FCar& Car : Cars)
	{
		Where.Add(Net.Tiles().IsValidIndex(Car.Tile) ? FIntPoint(Net.Tiles()[Car.Tile].X, Net.Tiles()[Car.Tile].Y) : FIntPoint(-1, -1));
	}
	Net.Build(Rails, Map, HasTrack);
	OnTile.SetNum(Net.Tiles().Num());
	const TArray<FWbRoadTile>& Tiles = Net.Tiles();
	int32 Dropped = 0;
	for (int32 I = Cars.Num() - 1; I >= 0; --I)
	{
		FCar& Car = Cars[I];
		const int32 T = Net.IndexAt(Where[I].X, Where[I].Y);
		if (T == INDEX_NONE || (Tiles[T].Edges & (1 << Car.In)) == 0 || (Tiles[T].Edges & (1 << Car.Out)) == 0)
		{
			Cars.RemoveAt(I, EAllowShrinking::No);
			++Dropped;
			continue;
		}
		Car.Tile = T;
	}
	for (FTown& Town : Towns) { FindTownTiles(Town); }
	StaticDirtyFrames = 3;   // rail (the decades): parked cars taken off with their street
	UE_LOG(LogWb, Display, TEXT("LogWb: traffic: the roads changed: %d road tiles, %d vehicles kept, %d taken off, %.2f ms"),
		Tiles.Num(), Cars.Num(), Dropped, (FPlatformTime::Seconds() - T0) * 1000.0);
}

void FWbTraffic::Populate(const wb::Snapshot& Snapshot)
{
	// As many about as the town's size and the decade give, per thousand people: moving and parked.
	const double Moving = Year < 1918 ? 0.8 : Year < 1950 ? 6.0 : Year < 1990 ? 14.0 : 18.0;   // without the core's busy-ness
	const double Parked = Year < 1918 ? 0.4 : Year < 1950 ? 5.0 : Year < 1990 ? 20.0 : 26.0;
	const double Scale = FWbTune::Get().F(TEXT("traffic.scale"), 1.0f);
	// rail (chunks): again for the same towns (a new year, a town grown past another thousand), the vehicles about stay:
	// those of kinds still on the roads that year, as many as the town wants now; the rest come or go.
	TArray<FCar> Kept;
	int32 KeptCount = 0;
	if (Towns.Num() == int32(Snapshot.towns.size()) && Cars.Num() > 0)
	{
		for (const FCar& Car : Cars) { if (Kinds.IsValidIndex(Car.Kind) && Year >= Kinds[Car.Kind].From && Year <= Kinds[Car.Kind].To) { Kept.Add(Car); } }
	}
	Towns.Reset();
	Cars.Reset();
	TownCentres.Reset();
	for (const wb::TownStatus& S : Snapshot.towns) { TownCentres.Add(FVector2D(S.cx * 8.0 + 4.0, S.cy * 8.0 + 4.0)); }
	const TArray<FWbRoadTile>& Tiles = Net.Tiles();
	TArray<int32> Choice;
	TArray<float> ChoiceWeight;
	float TotalWeight = 0.0f;
	for (int32 K = 0; K < Kinds.Num(); ++K)
	{
		if (Year < Kinds[K].From || Year > Kinds[K].To) { continue; }
		Choice.Add(K);
		ChoiceWeight.Add(Kinds[K].Weight);
		TotalWeight += Kinds[K].Weight;
	}
	if (Choice.Num() == 0) { return; }
	for (size_t t = 0; t < Snapshot.towns.size(); ++t)
	{
		const wb::TownStatus& S = Snapshot.towns[t];
		FTown Town;
		Town.Centre = FVector2D(S.cx * 8.0 + 4.0, S.cy * 8.0 + 4.0);
		Town.Radius = 512.0;   // the core's reach of a town (kTownReachTiles)
		FindTownTiles(Town);
		Town.Moving = FMath::Min(FMath::RoundToInt32(S.population * Moving * Scale / 1000.0), FMath::Min(300, Town.Tiles.Num()));
		if (BusyMap.Num() > 0)
		{
			// rail (the decades): as busy as the core says its roads are (wb::present::road_traffic, docs/core/api.md 17.7):
			// vehicles an hour on each tile, the motor share of them, and the seconds each spends crossing a tile.
			const double Dwell = FWbTune::Get().F(TEXT("traffic.dwell_s"), 2.0f);
			double PerHour = 0.0;
			for (const int32 I : Town.Tiles) { PerHour += BusyOf(I); }
			Town.Moving = FMath::Min(FMath::RoundToInt32(PerHour * MotorShare / 1000.0 * Dwell / 3600.0 * Scale), FMath::Min(300, Town.Tiles.Num()));
		}
		Town.Parked = FMath::Min(FMath::RoundToInt32(S.population * Parked * Scale / 1000.0), FMath::Min(500, Town.Kerbs.Num() * 2));
		const int32 TownIndex = Towns.Add(MoveTemp(Town));
		const FTown& Made = Towns[TownIndex];
		TSet<uint64> KerbTaken;
		int32 HaveMoving = 0, HaveParked = 0;
		for (const FCar& Car : Kept)
		{
			if (Car.Town != TownIndex) { continue; }
			if (Car.bParked ? HaveParked >= Made.Parked : HaveMoving >= Made.Moving) { continue; }
			(Car.bParked ? HaveParked : HaveMoving)++;
			if (Car.bParked) { KerbTaken.Add(uint64(Car.Tile) * 4 + Car.In); }
			Cars.Add(Car);
		}
		const int32 FirstNew = Cars.Num();
		KeptCount += HaveMoving + HaveParked;
		for (int32 N = 0; N < Made.Moving + Made.Parked; ++N)
		{
			const bool bParkedSlot = N >= Made.Moving;
			if (bParkedSlot ? N - Made.Moving < HaveParked : N < HaveMoving) { continue; }   // one of those kept
			FCar Car;
			Car.Town = TownIndex;
			Car.Rng = (uint32(S.id) * 2654435761u) ^ (uint32(N) * 2246822519u) ^ 0x9E3779B9u ^ (Kept.Num() > 0 ? PopulatedFor * 0x85EBCA6Bu : 0u);
			if (Car.Rng == 0) { Car.Rng = 1; }
			Car.Paint = uint8(Rand01(Car.Rng) * 255.0f);
			float Pick = Rand01(Car.Rng) * TotalWeight;
			Car.Kind = Choice.Last();
			for (int32 C = 0; C < Choice.Num(); ++C) { Pick -= ChoiceWeight[C]; if (Pick <= 0.0f) { Car.Kind = Choice[C]; break; } }
			const bool bParked = N >= Made.Moving;
			if (bParked)
			{
				// One to a side of a street's tile, facing the way the traffic keeps on that side.
				bool bOk = false;
				for (int32 Try = 0; Try < 6 && !bOk; ++Try)
				{
					const int32 I = Made.Kerbs[FMath::Min(int32(Rand01(Car.Rng) * Made.Kerbs.Num()), Made.Kerbs.Num() - 1)];
					const FWbRoadTile& T = Tiles[I];
					const int32 In = Rand01(Car.Rng) < 0.5f ? ((T.Edges & 1) ? 0 : 1) : ((T.Edges & 1) ? 2 : 3);
					if (KerbTaken.Contains(uint64(I) * 4 + In)) { continue; }
					KerbTaken.Add(uint64(I) * 4 + In);
					Car.Tile = I; Car.In = In; Car.Out = Opposite(In);
					Car.S = Net.WayLength(T, In, Car.Out) * (0.3 + 0.4 * Rand01(Car.Rng));
					bOk = true;
				}
				if (!bOk) { continue; }
				Car.bParked = true;
			}
			else if (!Place(Car, false)) { continue; }
			Cars.Add(Car);
		}
		for (int32 I = FirstNew; I < Cars.Num(); ++I)
		{
			// Where a new one is now is where it was a step ago: nothing jumps on its first frame.
			FCar& Car = Cars[I];
			const FWbRoadTile& T = Tiles[Car.Tile];
			Net.WayPoint(T, Car.In, Car.Out, Car.S, Car.Pos, Car.Dir);
			Car.WasPos = Car.Pos;
			Car.WasDir = Car.Dir;
		}
	}
	Stats.Towns = Towns.Num();
	int32 Parked2 = 0;
	for (const FCar& Car : Cars) { Parked2 += Car.bParked ? 1 : 0; }
	UE_LOG(LogWb, Display, TEXT("LogWb: traffic: %d: %d vehicles in %d towns (%d moving, %d parked) of %d kinds of the years, %d of them kept from before"), Year, Cars.Num(), Towns.Num(), Cars.Num() - Parked2, Parked2, Choice.Num(), KeptCount);
	StaticDirtyFrames = 3;   // the parked ones' instances again (their kerb places settle in the next steps)
}

void FWbTraffic::BuildCourts(const wb::Map& Map)
{
	// rail (the decades): the towns' parking courts (the core's yards, kYardParking: docs/core/api.md 17.5) with cars parked
	// nose-in, three bays of 2.5 m to a tile along the edge it is driven into from (a road beside it; inside a court, rows
	// back to back along its longer way). More of the bays are taken in later decades, fewer once the pods come. Each bay
	// picks its car from its own place, so building the courts again (a new street, a new year) keeps the cars that stay.
	CourtCars.Reset();
	const double Taken = (Year < 1975 ? 0.45 : Year < 2000 ? 0.62 : Year < 2030 ? 0.72 : 0.40) * FWbTune::Get().F(TEXT("traffic.court_share"), 1.0f);
	TArray<int32> CarKinds;
	TArray<float> Weights;
	float Total = 0.0f;
	for (int32 K = 0; K < Kinds.Num(); ++K)
	{
		if (Year < Kinds[K].From || Year > Kinds[K].To || Kinds[K].bBox || Kinds[K].Length > 5.4) { continue; }   // cars, not buses, lorries or vans
		CarKinds.Add(K);
		Weights.Add(Kinds[K].Weight);
		Total += Kinds[K].Weight;
	}
	if (CarKinds.Num() == 0 || Taken <= 0.0) { return; }
	const auto IsCourt = [&Map](int32 X, int32 Y)
	{
		if (!Map.has_tile(X, Y)) { return false; }
		const wb::Tile& T = Map.tile(X, Y);
		return T.yard == wb::kYardParking && wb::road_class(T.road) == 0 && T.track == 0 && (T.flags & wb::kTileBlocked) == 0 && T.station == 0 && T.depot == 0;
	};
	const auto IsRoad = [&Map](int32 X, int32 Y) { return Map.has_tile(X, Y) && wb::road_class(Map.tile(X, Y).road) != 0; };
	int32 Tiles = 0;
	for (int32 Y = 0; Y < Map.height() && CourtCars.Num() < 8000; ++Y)   // a bound well above a 4 km county's 2050 courts (about 3,000 cars)
	{
		for (int32 X = 0; X < Map.width(); ++X)
		{
			if (!IsCourt(X, Y)) { continue; }
			++Tiles;
			int32 Edge = -1;
			for (int32 E = 0; E < 4 && Edge < 0; ++E) { if (IsRoad(X + DX[E], Y + DY[E])) { Edge = E; } }
			if (Edge < 0)
			{
				const bool bRowsEW = IsCourt(X - 1, Y) || IsCourt(X + 1, Y);
				Edge = bRowsEW ? ((Y & 1) ? 2 : 0) : ((X & 1) ? 1 : 3);
			}
			const FVector2D Centre(X * 8.0 + 4.0, Y * 8.0 + 4.0);
			const FVector2D Out(DX[Edge], DY[Edge]);   // towards the road or the aisle: the cars' backs
			const FVector2D Along(-Out.Y, Out.X);
			for (int32 B = -1; B <= 1; ++B)
			{
				uint32 Rng = HashCombineFast(GetTypeHash(FIntPoint(X, Y)), uint32(B + 2) * 0x9E3779B9u) | 1u;
				Rand01(Rng);
				if (Rand01(Rng) >= Taken) { continue; }
				float Pick = Rand01(Rng) * Total;
				int32 Kind = CarKinds.Last();
				for (int32 C = 0; C < CarKinds.Num(); ++C) { Pick -= Weights[C]; if (Pick <= 0.0f) { Kind = CarKinds[C]; break; } }
				FCar Car;
				Car.Kind = Kind;
				Car.bParked = true;
				Car.Rng = Rng;
				Car.Paint = uint8(Rand01(Rng) * 255.0f);
				// Nose in: its back a little in from the edge, not quite square and not quite in the middle of its bay.
				const double Back = 3.55 - 0.25 * Rand01(Rng);
				const double Turn = FMath::DegreesToRadians((Rand01(Rng) - 0.5f) * 7.0f);
				Car.Dir = (-Out).GetRotated(FMath::RadiansToDegrees(Turn)).GetSafeNormal();
				Car.Pos = Centre + Out * (Back - Kinds[Kind].Length * 0.5) + Along * (B * 2.5 + (Rand01(Rng) - 0.5f) * 0.3);
				Car.WasPos = Car.Pos;
				Car.WasDir = Car.Dir;
				CourtCars.Add(MoveTemp(Car));
			}
		}
	}
	StaticDirtyFrames = 3;
	if (Year != CourtsLogged)
	{
		CourtsLogged = Year;
		UE_LOG(LogWb, Display, TEXT("LogWb: traffic: %d: %d cars parked on %d tiles of parking courts (%.0f %% of the bays)"), Year, CourtCars.Num(), Tiles, Taken * 100.0);
	}
}

bool FWbTraffic::Place(FCar& Car, bool bParked)
{
	if (!Towns.IsValidIndex(Car.Town) || Towns[Car.Town].Tiles.Num() == 0) { return false; }
	const FTown& Town = Towns[Car.Town];
	int32 Pick = Town.Tiles[FMath::Min(int32(Rand01(Car.Rng) * Town.Tiles.Num()), Town.Tiles.Num() - 1)];
	if (BusyMap.Num() > 0)
	{
		// Where the roads are busiest, most are (the core's busy-ness): a few tries, the busiest taken.
		for (int32 Try = 0; Try < 3; ++Try)
		{
			const int32 Other = Town.Tiles[FMath::Min(int32(Rand01(Car.Rng) * Town.Tiles.Num()), Town.Tiles.Num() - 1)];
			if (BusyOf(Other) > BusyOf(Pick)) { Pick = Other; }
		}
	}
	const FWbRoadTile& T = Net.Tiles()[Pick];
	Car.Tile = Net.IndexAt(T.X, T.Y);
	TArray<int32, TInlineAllocator<4>> Ins;
	for (int32 E = 0; E < 4; ++E) { if (T.Edges & (1 << E)) { Ins.Add(E); } }
	if (Ins.Num() == 0) { return false; }
	Car.In = Ins[FMath::Min(int32(Rand01(Car.Rng) * Ins.Num()), Ins.Num() - 1)];
	Car.Out = ChooseOut(Car, Car.Tile, Car.In);
	Car.S = Net.WayLength(T, Car.In, Car.Out) * Rand01(Car.Rng);
	Car.Speed = 0.0;
	Car.bParked = bParked;
	return true;
}

int32 FWbTraffic::ChooseOut(FCar& Car, int32 Tile, int32 In) const
{
	const FWbRoadTile& T = Net.Tiles()[Tile];
	const FTown* Town = Towns.IsValidIndex(Car.Town) ? &Towns[Car.Town] : nullptr;
	float Weights[4] = { 0, 0, 0, 0 };
	float Total = 0.0f;
	for (int32 E = 0; E < 4; ++E)
	{
		if (E == In || !(T.Edges & (1 << E))) { continue; }
		float W = E == Opposite(In) ? 4.0f : 1.5f;
		const int32 Next = Net.Beyond(Tile, E);
		if (Next == INDEX_NONE) { W *= 0.05f; }   // off the map: rarely (it comes back elsewhere)
		else
		{
			const FWbRoadTile& N = Net.Tiles()[Next];
			if (N.Class < T.Class) { W *= 0.3f; }   // from a street into a lane: seldom
			if (Town && FVector2D::Distance(N.Centre(), Town->Centre) > Town->Radius * 1.15) { W *= 0.15f; }   // it keeps to its town
			if (BusyMap.Num() > 0) { W *= FMath::Clamp((float(BusyOf(Next)) + 10.0f) / (float(BusyOf(Tile)) + 10.0f), 0.15f, 2.5f); }   // to the busier road
		}
		Weights[E] = W;
		Total += W;
	}
	if (Total <= 0.0f) { return In; }   // a dead end: it turns round
	float Pick = Rand01(Car.Rng) * Total;
	for (int32 E = 0; E < 4; ++E) { Pick -= Weights[E]; if (Weights[E] > 0.0f && Pick <= 0.0f) { return E; } }
	for (int32 E = 3; E >= 0; --E) { if (Weights[E] > 0.0f) { return E; } }
	return In;
}

bool FWbTraffic::CrossingClosed(int32 Tile) const
{
	// The gates close for a train within 60 m, or one running toward the crossing within 250 m.
	const FVector2D C = Net.Tiles()[Tile].Centre();
	for (int32 I = 0; I < TrainPoints.Num(); ++I)
	{
		const FVector2D P(TrainPoints[I].X, TrainPoints[I].Y);
		const double D = FVector2D::Distance(P, C);
		if (D < 60.0) { return true; }
		if (D < 250.0 && TrainSpeeds[I] > 1.0f && FVector2D::DotProduct(TrainHeads[I], (C - P) / D) > 0.3) { return true; }
	}
	return false;
}

void FWbTraffic::Step(double Dt)
{
	const TArray<FWbRoadTile>& Tiles = Net.Tiles();
	for (TArray<int32>& L : OnTile) { L.Reset(); }
	for (int32 I = 0; I < Cars.Num(); ++I) { if (!Cars[I].bParked && OnTile.IsValidIndex(Cars[I].Tile)) { OnTile[Cars[I].Tile].Add(I); } }
	const double EraSlow = Year < 1918 ? 0.7 : 1.0;
	TMap<int32, bool> Closed;
	int32 Waiting = 0;
	for (int32 I = 0; I < Cars.Num(); ++I)
	{
		FCar& Car = Cars[I];
		Car.WasPos = Car.Pos;
		Car.WasDir = Car.Dir;
		Car.WasRolled = Car.Rolled;
		if (Car.bParked) { continue; }
		const FKind& Kind = Kinds[Car.Kind];
		const FWbRoadTile& T = Tiles[Car.Tile];
		const double Len = Net.WayLength(T, Car.In, Car.Out);
		double Want = FMath::Min(Kind.MaxSpeed, ClassSpeed(T.Class)) * EraSlow;
		if (Car.In == Car.Out) { Want = FMath::Min(Want, 2.5); }
		else if (Car.Out != Opposite(Car.In)) { Want = FMath::Min(Want, 5.0); }
		// The gap ahead: the nearest vehicle in its lane on this tile and on the next, and where it must stop.
		double Gap = 1e9;
		for (const int32 J : OnTile[Car.Tile])
		{
			if (J == I) { continue; }
			const FCar& Other = Cars[J];
			if ((Other.In == Car.In || Other.Out == Car.Out) && Other.S > Car.S)
			{
				Gap = FMath::Min(Gap, Other.S - Car.S - Kind.Ahead - Kinds[Other.Kind].Behind);
			}
		}
		const double Left = Len - Car.S;
		const int32 Next = Net.Beyond(Car.Tile, Car.Out);
		if (Next != INDEX_NONE)
		{
			const int32 NextIn = Opposite(Car.Out);
			const FWbRoadTile& N = Tiles[Next];
			bool bStop = false, bGiveWay = false;
			for (const int32 J : OnTile[Next])
			{
				const FCar& Other = Cars[J];
				if (Other.In == NextIn) { Gap = FMath::Min(Gap, Left + Other.S - Kind.Ahead - Kinds[Other.Kind].Behind); }
				else if (N.Degree() >= 3) { bGiveWay = true; }   // another is crossing the junction from another side
			}
			// Held at a junction for a while: it goes on, carefully (the gap ahead still holds). Two junctions side by side
			// would otherwise wait on each other for ever, and the queues behind them with them.
			if (bGiveWay && Car.Waited > 4.0f + 2.0f * Rand01(Car.Rng)) { bGiveWay = false; }
			bStop = bGiveWay;
			if (N.bCrossing)
			{
				bool* Known = Closed.Find(Next);
				const bool bClosed = Known ? *Known : Closed.Add(Next, CrossingClosed(Next));
				bStop = bStop || bClosed;
			}
			// A vehicle already over the line goes on: only one that can still stop does.
			if (bStop && Left - Kind.Ahead > 0.5) { Gap = FMath::Min(Gap, Left - Kind.Ahead - 1.0); }
			Car.Waited = bGiveWay && Car.Speed < 0.5 ? Car.Waited + float(Dt) : (Car.Speed > 2.0 ? 0.0f : Car.Waited);
		}
		const double Safe = Gap >= 1e8 ? Want : FMath::Sqrt(FMath::Max(0.0, 2.0 * 4.0 * (Gap - 1.5)));
		const double Target = FMath::Min(Want, Safe);
		Car.Speed = Target > Car.Speed ? FMath::Min(Target, Car.Speed + 1.8 * Dt) : FMath::Max(Target, Car.Speed - 7.0 * Dt);
		Car.Speed = FMath::Max(Car.Speed, 0.0);
		Car.bWaiting = Car.Speed < 0.2 && Target < 0.5;
		Waiting += Car.bWaiting ? 1 : 0;
		Car.S += Car.Speed * Dt;
		Car.Rolled += Car.Speed * Dt;
		double Length = Len;
		while (Car.S >= Length)
		{
			const int32 To = Net.Beyond(Car.Tile, Car.Out);
			if (To == INDEX_NONE)
			{
				// Off the map's edge: it comes back somewhere in its town, out of the way of the eye at the edge.
				Place(Car, false);
				break;
			}
			Car.S -= Length;
			Car.In = Opposite(Car.Out);
			Car.Tile = To;
			Car.Out = ChooseOut(Car, To, Car.In);
			Length = Net.WayLength(Tiles[To], Car.In, Car.Out);
		}
	}
	Stats.Waiting = Waiting;
	for (FCar& Car : Cars)
	{
		const FWbRoadTile& T = Tiles[Car.Tile];
		Net.WayPoint(T, Car.In, Car.Out, Car.S, Car.Pos, Car.Dir);
		if (!Car.bParked)
		{
			// The front wheels turn to the way's bend two metres on (as far as this tile goes), smoothly.
			FVector2D P2, D2;
			Net.WayPoint(T, Car.In, Car.Out, Car.S + 2.0, P2, D2);
			const double Bend = FMath::Atan2(Car.Dir.X * D2.Y - Car.Dir.Y * D2.X, FVector2D::DotProduct(Car.Dir, D2)) / 2.0;
			const float Want = float(FMath::Atan(Kinds[Car.Kind].Wheelbase * Bend));
			Car.Steer += (Want - Car.Steer) * 0.35f;
			// Where it has been, for a trailer to follow.
			if (Car.Trail.Num() == 0 || FVector2D::DistSquared(Car.Trail[0], Car.Pos) > 0.25)
			{
				Car.Trail.Insert(Car.Pos, 0);
				if (Car.Trail.Num() > 60) { Car.Trail.SetNum(60); }
			}
		}
		if (Car.bParked)
		{
			// At the kerb: a lane's width further out than the moving traffic, on its own side.
			const FVector2D Left(-Car.Dir.Y, Car.Dir.X);
			Car.Pos += Left * (FWbRoadNet::LaneOffset(T) * 0.55 + Kinds[Car.Kind].Width * 0.5);
		}
		if (Car.WasPos.IsNearlyZero()) { Car.WasPos = Car.Pos; Car.WasDir = Car.Dir; }
	}
}

void FWbTraffic::Update(const wb::Snapshot& Snapshot, const FWbTrainRender& Trains, double GameSeconds, const AWbTerrain* Terrain)
{
	if (!bBuilt || !Owner || Net.Tiles().Num() == 0) { return; }
	const double T0 = FPlatformTime::Seconds();
	// The year the world shows: the game's, or (to try a decade) the tune's decade.year.
	const int32 Forced = FMath::RoundToInt32(FWbTune::Get().F(TEXT("decade.year"), FWbTune::Get().F(TEXT("traffic.year"), 0.0f)));
	Year = Forced > 0 ? Forced : Snapshot.year;
	Stats.Year = Year;
	// The counts follow the decade and the towns' sizes (to the nearest thousand people).
	uint32 Sig = uint32(Year) * 2654435761u;
	for (const wb::TownStatus& T : Snapshot.towns) { Sig = Sig * 16777619u + (T.population / 1000u) + T.id; }
	// rail (the decades): how busy each road is (the core's, docs/core/api.md 17.7), again when the map or the year changes.
	// (only when the roads changed, a new year, or once an economy month: road_traffic walks every tile of the map, 16 ms on a
	// 16 km county, and a growing town hands over a new map snapshot several times a second)
	if (bBusyDirty || Year != BusyYear || int32(Snapshot.economy_month) != BusyMonth || BusyW == 0)
	{
		BusySeen = Snapshot.map.get();
		bBusyDirty = false;
		BusyMonth = int32(Snapshot.economy_month);
		BusyYear = Year;
		std::vector<wb::u16> PerTile;
		FWbRailSim::RoadTraffic(Snapshot, PerTile);
		BusyMap.SetNumUninitialized(int32(PerTile.size()));
		for (int32 I = 0; I < BusyMap.Num(); ++I) { BusyMap[I] = PerTile[size_t(I)]; }
		BusyW = Snapshot.map ? Snapshot.map->map.width() : 0;
		MotorShare = FWbRailSim::MotorSharePermille(Year);
	}
	if (Sig != PopulatedFor) { PopulatedFor = Sig; Populate(Snapshot); }
	// rail (the decades): the parking courts' cars, again for a new year or a changed map (at most every two seconds).
	if (Snapshot.map && (Year != CourtsYear || (Snapshot.map.get() != CourtsSeen && FPlatformTime::Seconds() - CourtsAt > 2.0)))
	{
		CourtsYear = Year;
		CourtsSeen = Snapshot.map.get();
		CourtsAt = FPlatformTime::Seconds();
		BuildCourts(Snapshot.map->map);
	}
	// The trains, for the crossings: every vehicle's middle in map metres and its heading.
	TrainPoints.Reset(); TrainHeads.Reset(); TrainSpeeds.Reset();
	const TArray<FWbRailFrame>& Bodies = Trains.GetBodies();
	const FVector Origin = WbRail::Origin();
	for (const FWbTrainState& Train : Trains.GetTrains())
	{
		for (int32 V = 0; V < Train.NumVehicles; ++V)
		{
			if (!Bodies.IsValidIndex(Train.FirstVehicle + V)) { continue; }
			const FWbRailFrame& B = Bodies[Train.FirstVehicle + V];
			if (B.O.Z < -1.0e4) { continue; }
			TrainPoints.Add(B.O + Origin);
			TrainHeads.Add(FVector2D(-B.Y.X, -B.Y.Y).GetSafeNormal());
			TrainSpeeds.Add(float(Train.Speed));
		}
	}
	// Fixed steps on the game's clock; after a jump (a film's cut, a load) only the last stretch is lived through.
	const double Before = Clock;
	Clock = GameSeconds;
	const int64 Target = FMath::FloorToInt64(Clock / StepSeconds);
	int64 Due = Target - StepsDone;
	if (Due > 50 || Clock < Before) { StepsDone = Target - 50; Due = FMath::Min<int64>(Due, 50); }
	if (Due < 0) { StepsDone = Target; Due = 0; }
	for (int64 I = 0; I < Due; ++I) { Step(StepSeconds); }
	StepsDone = Target;
	const double T1 = FPlatformTime::Seconds();
	Draw(FMath::Clamp(Clock / StepSeconds - double(Target), 0.0, 1.0), Terrain);
	Stats.StepMs = (T1 - T0) * 1000.0;
	Stats.DrawMs = (FPlatformTime::Seconds() - T1) * 1000.0;
	int32 Parked = 0;
	for (const FCar& Car : Cars) { Parked += Car.bParked ? 1 : 0; }
	Stats.Parked = Parked + CourtCars.Num();   // rail (the decades): and the courts' cars
	Stats.Moving = Cars.Num() - Parked;
}

FWbTraffic::FDrawn& FWbTraffic::ArtBatch(FName Mesh, FName PaintSlot, int32 Paint, const FLinearColor& Colour, bool bStatic)
{
	const FString Key = (bStatic ? TEXT("parked|") : TEXT("")) + (PaintSlot.IsNone() ? Mesh.ToString() : FString::Printf(TEXT("%s#%d"), *Mesh.ToString(), Paint));
	FDrawn& D = ArtDrawn.FindOrAdd(Key);
	D.bStatic = bStatic;
	if (D.Component.IsValid() || !Owner) { return D; }
	UInstancedStaticMeshComponent* C = WbRail::MakeInstances(Owner, Mesh, WbWeather::NumFloats, true);
	if (!C) { return D; }
	C->SetHasPerInstancePrevTransforms(true);
	// The paint slot of this mesh tinted with the vehicle's colour (the slot carries only its dirt and detail).
	if (!PaintSlot.IsNone())
	{
		if (UStaticMesh* M = C->GetStaticMesh())
		{
			const TArray<FStaticMaterial>& Slots = M->GetStaticMaterials();
			for (int32 i = 0; i < Slots.Num(); ++i)
			{
				if (Slots[i].MaterialSlotName != PaintSlot && Slots[i].ImportedMaterialSlotName != PaintSlot) { continue; }
				if (UMaterialInterface* Base = C->GetMaterial(i))
				{
					UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, Owner);
					Mid->SetVectorParameterValue(TEXT("Tint"), Colour);
					C->SetMaterial(i, Mid);
				}
			}
		}
	}
	D.Component = C;
	return D;
}

void FWbTraffic::Draw(double Alpha, const AWbTerrain* Terrain)
{
	for (FDrawn& D : Drawn) { D.Xf.Reset(); }
	const bool bStaticToo = StaticDirtyFrames > 0;   // rail (the decades): the parked cars' instances too, this frame
	StaticDirtyFrames = FMath::Max(StaticDirtyFrames - 1, 0);
	for (TPair<FString, FDrawn>& A : ArtDrawn) { if (!A.Value.bStatic || bStaticToo) { A.Value.Xf.Reset(); A.Value.Custom.Reset(); } }
	const FVector Origin = WbRail::Origin();
	// Engine A (night 3): on a road bridge's deck the traffic drives at the deck, not on the river under it.
	const auto Ground = [Terrain, this](const FVector2D& Q) { double Deck = 0.0; return Net.DeckAt(Q.X, Q.Y, Deck) ? Deck : Terrain ? Terrain->HeightAt(Q.X, Q.Y) : 0.0; };
	for (const TArray<FCar>* List : { &Cars, &CourtCars })   // rail (the decades): the streets' vehicles, then the courts' cars
	for (const FCar& Car : *List)
	{
		const FKind& Kind = Kinds[Car.Kind];
		if (Car.bParked && Kind.bArt && !bStaticToo) { continue; }   // its instances stand as they were written
		const FVector2D P = FMath::Lerp(Car.WasPos, Car.Pos, Alpha);
		FVector2D D = (Car.WasDir * (1.0 - Alpha) + Car.Dir * Alpha).GetSafeNormal();
		if (D.IsNearlyZero()) { D = Car.Dir; }
		const double Half = Kind.Length * 0.5;
		const double ZF = Ground(P + D * Half), ZB = Ground(P - D * Half);
		const double Z = 0.5 * (ZF + ZB) + 0.05;
		const FVector Forward = FVector(D.X, D.Y, (ZF - ZB) / FMath::Max(Kind.Length, 0.5)).GetSafeNormal();
		if (Kind.bArt)
		{
			// The art: the body facing its way, its wheels rolled by the distance run and the front ones turned.
			const FWbRailFrame Body = FWbRailFrame::Facing(FVector(P.X, P.Y, Z - 0.05) - Origin, Forward, FVector::UpVector);
			const double Rolled = FMath::Lerp(Car.WasRolled, Car.Rolled, Alpha);
			const int32 Paint = Kind.Palette.Num() ? Car.Paint % Kind.Palette.Num() : 0;
			const FLinearColor Colour = Kind.Palette.Num() ? Kind.Palette[Paint] : FLinearColor::White;
			float Weather[WbWeather::NumFloats];
			const FWbAssetInfo* Info = FWbAssets::Get().Find(Kind.Asset);
			WbWeather::Fill(Weather, 0.5f, 1.0f, Info ? WbWeather::ForVehicle(*Info, Car.Rng) : FWbWeatherInstance());
			const auto Put = [&](FDrawn& Batch, const FTransform& Xf)
			{
				Batch.Xf.Add(Xf);
				Batch.Custom.Append(Weather, WbWeather::NumFloats);
			};
			const auto PutWheels = [&](const FWbRailFrame& Frame, const TArray<FKind::FWheel>& Wheels)
			{
				for (const FKind::FWheel& W : Wheels)
				{
					FWbRailFrame F = Frame.Child(W.At);
					if (W.bSteer) { F = F.AboutZ(-double(Car.Steer)); }
					// A left wheel is the right one turned about Z: its own X runs the other way, so it turns back.
					F = W.bLeft ? F.AboutZ(UE_DOUBLE_PI).AboutX(-Rolled / W.Radius) : F.AboutX(Rolled / W.Radius);
					Put(ArtBatch(W.Mesh, NAME_None, 0, FLinearColor::White, Car.bParked), F.ToUE());
				}
			};
			Put(ArtBatch(Kind.Asset, Kind.PaintSlot, Paint, Colour, Car.bParked), Body.ToUE());
			PutWheels(Body, Kind.Wheels);
			// modes (engine C): most working lorries are seen loaded
			if (Kind.Cargo.Num() && ((uint32(Car.Paint) * 2654435761u + uint32(Car.Town + 7) * 40503u) >> 8) % 10u < 7u)   // stable per vehicle (its Rng moves)
			 { for (const FKind::FWheel& C : Kind.Cargo) { Put(ArtBatch(C.Mesh, NAME_None, 0, FLinearColor::White, Car.bParked), Body.Child(C.At).ToUE()); } }
			if (!Kind.Trailer.IsNone())
			{
				// The trailer: its kingpin on the tractor's hitch, its axles following the way the tractor has come.
				const FVector Pin = Body.Point(Kind.Hitch) + Origin;
				// The trailer's rear axle lies on the tractor's track (the trail of its middle): the hitch's distance behind the
				// middle and the kingpin's to the rear axle, walked back along it.
				const double Reach = Kind.TrailerWheels.Num() ? Kind.TrailerWheels.Last().At.Y - Kind.Kingpin.Y : 6.0;
				const double Along = Kind.Hitch.Y + Reach;
				FVector2D Back = P - D * Along;
				double Walked = 0.0;
				FVector2D Prev = P;
				for (const FVector2D& T : Car.Trail)
				{
					const double Step = FVector2D::Distance(Prev, T);
					if (Walked + Step >= Along && Step > 1e-6) { Back = FMath::Lerp(Prev, T, (Along - Walked) / Step); break; }
					Walked += Step;
					Prev = T;
				}
				FVector2D TD = (FVector2D(Pin.X, Pin.Y) - Back).GetSafeNormal();
				if (TD.IsNearlyZero()) { TD = D; }
				const double TZ = Ground(Back);
				const FVector TForward = FVector(TD.X, TD.Y, (Pin.Z - Kind.Kingpin.Z - TZ) / FMath::Max(Reach, 1.0)).GetSafeNormal();
				FWbRailFrame Trailer = FWbRailFrame::Facing(Pin - Origin, TForward, FVector::UpVector);
				Trailer.O = Trailer.O - Trailer.X * Kind.Kingpin.X - Trailer.Y * Kind.Kingpin.Y - Trailer.Z * Kind.Kingpin.Z;
				const int32 TPaint = Paint;
				Put(ArtBatch(Kind.Trailer, Kind.TrailerPaintSlot, TPaint, Colour, Car.bParked), Trailer.ToUE());
				PutWheels(Trailer, Kind.TrailerWheels);
			}
			continue;
		}
		// The stand-in: a body box from 0.3 m up, and a cab on it (as long as the body for a bus, lorry or van).
		const FVector ForwardUE(Forward.X, -Forward.Y, Forward.Z);
		const FQuat Rot = FRotationMatrix::MakeFromXZ(ForwardUE, FVector::UpVector).ToQuat();
		const double BodyH = Kind.Height * (Kind.bBox ? 0.62 : 0.5) - 0.3;
		const double CabH = Kind.Height - 0.3 - BodyH;
		const double CabL = Kind.bBox ? Kind.Length * 0.97 : Kind.Length * 0.52;
		const FVector Base = Wb::ToUE(P.X, P.Y, Z);
		const FVector Up = Rot.GetUpVector();
		const FVector Fwd = Rot.GetForwardVector();
		FDrawn& Out = Drawn[Car.Kind];
		Out.Xf.Add(FTransform(Rot, Base + Up * (30.0 + BodyH * 50.0), FVector(Kind.Length, Kind.Width, BodyH)));
		Out.Xf.Add(FTransform(Rot, Base + Up * (30.0 + BodyH * 100.0 + CabH * 50.0) - Fwd * (Kind.bBox ? 0.0 : Kind.Length * 8.0), FVector(CabL, Kind.Width * 0.94, CabH)));
	}
	DrawFleet(Terrain);   // modes (engine C): the player's buses and lorries
	for (TPair<FString, FDrawn>& Pair : ArtDrawn)
	{
		FDrawn& D = Pair.Value;
		UInstancedStaticMeshComponent* C = D.Component.Get();
		if (!C || (D.bStatic && !bStaticToo)) { continue; }
		if (C->GetInstanceCount() != D.Xf.Num())
		{
			C->ClearInstances();
			if (D.Xf.Num() > 0) { C->AddInstances(D.Xf, false, true); }
		}
		else if (D.Xf.Num() > 0)
		{
			C->BatchUpdateInstancesTransforms(0, D.Xf, true, false, false);
		}
		for (int32 i = 0; i < D.Xf.Num(); ++i) { C->SetCustomData(i, MakeArrayView(&D.Custom[i * WbWeather::NumFloats], WbWeather::NumFloats), false); }
		C->MarkRenderStateDirty();
	}
	static UStaticMesh* Cube = nullptr;
	static UMaterialInterface* Marker = nullptr;
	if (!Cube) { Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")); if (Cube) { Cube->AddToRoot(); } }
	if (!Marker) { Marker = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_Marker.M_Marker")); if (Marker) { Marker->AddToRoot(); } }
	if (!Cube) { return; }
	for (int32 K = 0; K < Drawn.Num(); ++K)
	{
		FDrawn& D = Drawn[K];
		UInstancedStaticMeshComponent* C = D.Component.Get();
		if (!C && D.Xf.Num() == 0) { continue; }
		if (!C)
		{
			C = NewObject<UInstancedStaticMeshComponent>(Owner);
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(Cube);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCanEverAffectNavigation(false);
			C->SetCastShadow(true);
			if (Marker)
			{
				UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Marker, Owner);
				const FLinearColor Base(0.75f, 0.58f, 0.46f);   // what M_Marker's own colour is at its default
				const FLinearColor Want = Kinds[K].Colour;
				Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(Want.R / Base.R, Want.G / Base.G, Want.B / Base.B));
				C->SetMaterial(0, Mid);
			}
			C->SetupAttachment(Owner->GetRootComponent());
			C->RegisterComponent();
			D.Component = C;
		}
		if (C->GetInstanceCount() != D.Xf.Num())
		{
			C->ClearInstances();
			if (D.Xf.Num() > 0) { C->AddInstances(D.Xf, false, true); }
		}
		else if (D.Xf.Num() > 0)
		{
			C->BatchUpdateInstancesTransforms(0, D.Xf, true, true, false);
		}
		D.Shown = D.Xf.Num();
	}
}

// >>> modes (engine C, night 3)
void FWbTraffic::DrawFleet(const AWbTerrain* Terrain)
{
	FleetLamps.Reset();
	if (Fleet.Num() == 0) { return; }
	LampClock = Clock;
	const FVector Origin = WbRail::Origin();
	static TSet<FName> Logged;
	for (const FFleetCar& Car : Fleet)
	{
		if (!Car.bVisible) { continue; }
		const FKind* Found = nullptr;
		for (const FKind& K : Kinds) { if (K.Asset == Car.Asset) { Found = &K; break; } }
		if (!Found || !Found->bArt)
		{
			if (!Logged.Contains(Car.Asset)) { Logged.Add(Car.Asset); UE_LOG(LogWb, Warning, TEXT("LogWb: traffic: the player's vehicle %s has no road-vehicle art imported; not drawn"), *Car.Asset.ToString()); }
			continue;
		}
		const FKind& Kind = *Found;
		// Onto the ambient cars' own lane: the difference between our way point and the core's middle moves the whole vehicle.
		FVector Shift = FVector::ZeroVector;
		if (Car.Middle.bValid)
		{
			const int32 I = Net.IndexAt(Car.Middle.X, Car.Middle.Y);
			if (I != INDEX_NONE)
			{
				const FWbRoadTile& T = Net.Tiles()[I];
				FVector2D P, D;
				Net.WayPoint(T, Car.Middle.Entry & 3, Car.Middle.Exit & 3, FMath::Clamp(Car.Middle.Along, 0.0, 1.0) * Net.WayLength(T, Car.Middle.Entry & 3, Car.Middle.Exit & 3), P, D);
				const FVector2D Delta = P - FVector2D(Car.Pos.X, Car.Pos.Y);
				if (Delta.SizeSquared() < 9.0) { Shift = FVector(Delta.X, Delta.Y, 0.0); }   // a lane's width at most: a stale place is ignored
			}
		}
		// On the drawn land, except where the core has it well above the land (a bridge's deck): then the core's own height.
		// Engine A: a road bridge's deck tiles (FWbRoadNet::DeckAt) first, as the ambient traffic drives them.
		const double CoreZ = Car.Pos.Z;
		const bool bDeck = Car.Middle.DeckM >= 0.0 || (Terrain && CoreZ - Terrain->HeightAt(Car.Pos.X, Car.Pos.Y) > 1.0);
		const auto Ground = [Terrain, bDeck, CoreZ, this](const FVector& Q)
		{
			double Deck = 0.0;
			if (Net.DeckAt(Q.X, Q.Y, Deck)) { return Deck; }
			return (Terrain && !bDeck) ? Terrain->HeightAt(Q.X, Q.Y) : CoreZ;
		};
		const FVector P = Car.Pos + Shift;
		FVector F = FVector(Car.Forward.X, Car.Forward.Y, 0.0).GetSafeNormal();
		if (F.IsNearlyZero()) { F = FVector(0, 1, 0); }
		const double Half = Kind.Length * 0.5;
		const double ZF = Ground(P + F * Half), ZB = Ground(P - F * Half);
		const FVector Forward = FVector(F.X, F.Y, (ZF - ZB) / FMath::Max(Kind.Length, 0.5)).GetSafeNormal();
		const FWbRailFrame Body = FWbRailFrame::Facing(FVector(P.X, P.Y, 0.5 * (ZF + ZB)) - Origin, Forward, FVector::UpVector);
		const int32 Paint = 1000 + (Car.Company & 255);   // the company's colour: one batch per company and mesh
		float Weather[WbWeather::NumFloats];
		const FWbAssetInfo* Info = FWbAssets::Get().Find(Kind.Asset);
		WbWeather::Fill(Weather, 0.5f, 1.0f, Info ? WbWeather::ForVehicle(*Info, Car.Id * 2654435761u) : FWbWeatherInstance());
		const auto Put = [&](FDrawn& Batch, const FTransform& Xf) { Batch.Xf.Add(Xf); Batch.Custom.Append(Weather, WbWeather::NumFloats); };
		const auto PutWheels = [&](const FWbRailFrame& Frame, const TArray<FKind::FWheel>& Wheels)
		{
			for (const FKind::FWheel& W : Wheels)
			{
				FWbRailFrame Fr = Frame.Child(W.At);
				if (W.bSteer) { Fr = Fr.AboutZ(-double(Car.Steer)); }
				Fr = W.bLeft ? Fr.AboutZ(UE_DOUBLE_PI).AboutX(-Car.Rolled / W.Radius) : Fr.AboutX(Car.Rolled / W.Radius);
				Put(ArtBatch(W.Mesh, NAME_None, 0, FLinearColor::White), Fr.ToUE());
			}
		};
		Put(ArtBatch(Kind.Asset, Kind.PaintSlot, Paint, Car.Livery), Body.ToUE());
		PutWheels(Body, Kind.Wheels);
		// Its load on the bed (the art's bed anchor: the floor's middle), when it carries something.
		const auto PutLoad = [&](const FWbRailFrame& Frame, FName Asset, FName Mesh, int32 Count)
		{
			const FWbAssetInfo* A = FWbAssets::Get().Find(Asset);
			const FVector* Bed = A ? A->Anchors.Find(FName(TEXT("bed"))) : nullptr;
			if (!Bed || Mesh.IsNone() || !WbRail::FindMesh(Mesh)) { return; }
			double BedLen = 6.0;
			if (A->Sidecar.IsValid()) { A->Sidecar->TryGetNumberField(TEXT("bed_length"), BedLen); }
			for (int32 k = 0; k < Count; ++k)
			{
				const double Y = Count > 1 ? (k - (Count - 1) * 0.5) * (BedLen / Count) : 0.0;
				Put(ArtBatch(Mesh, NAME_None, 0, FLinearColor::White), Frame.Child(*Bed + FVector(0.0, Y, 0.0)).ToUE());
			}
		};
		// its own load (the art's cargo part: sacks, a sheeted load) when it carries something; else one of art 13's loads on the bed
		if (!Car.Load.IsNone() && Kind.Cargo.Num()) { for (const FKind::FWheel& C : Kind.Cargo) { Put(ArtBatch(C.Mesh, NAME_None, 0, FLinearColor::White), Body.Child(C.At).ToUE()); } }
		else if (!Car.Load.IsNone() && Kind.Trailer.IsNone()) { PutLoad(Body, Kind.Asset, Car.Load, 1); }
		// Brake lights while it slows or stands; the near-side indicators blinking while it stands at its stop, the off-side
		// ones as it pulls away (keep left: the kerb is on the left).
		const auto Lamps = [&](const FWbRailFrame& Frame, FName Asset)
		{
			const FWbAssetInfo* A = FWbAssets::Get().Find(Asset);
			if (!A) { return; }
			const bool bBrake = Car.State == 5 || Car.State == 7 || Car.State == 8 || Car.State == 9;
			const bool bBlinkOn = FMath::Fmod(LampClock + double(Car.Id % 5) * 0.11, 0.8) < 0.4;
			const bool bLeft = Car.State == 8 && bBlinkOn, bRight = Car.State == 6 && bBlinkOn;
			for (const TPair<FName, FVector>& L : A->Anchors)
			{
				const FString N = L.Key.ToString();
				if (bBrake && N.StartsWith(TEXT("light_brake"))) { FleetLamps.Add({ Frame.Point(L.Value) + Origin, FLinearColor(1.0f, 0.04f, 0.02f), 9.0f, 0.35f }); }
				else if (N.StartsWith(TEXT("indicator")))
				{
					const bool bNear = N.EndsWith(TEXT("l"));   // indicator_fl, _rl
					if ((bNear && bLeft) || (!bNear && bRight)) { FleetLamps.Add({ Frame.Point(L.Value) + Origin, FLinearColor(1.0f, 0.45f, 0.02f), 10.0f, 0.3f }); }
				}
			}
		};
		Lamps(Body, Kind.Asset);
		if (Car.bTrailer && !Kind.Trailer.IsNone())
		{
			const FVector TP = Car.TrailerPos + Shift;
			FVector TF = FVector(Car.TrailerForward.X, Car.TrailerForward.Y, 0.0).GetSafeNormal();
			if (TF.IsNearlyZero()) { TF = F; }
			const FVector Pin = Body.Point(Kind.Hitch) + Origin;   // the kingpin sits on the tractor's hitch
			const double TZ = Ground(TP - TF * 4.0);
			const FVector TForward = FVector(TF.X, TF.Y, (Pin.Z - Kind.Kingpin.Z - TZ) / 8.0).GetSafeNormal();
			FWbRailFrame Trailer = FWbRailFrame::Facing(Pin - Origin, TForward, FVector::UpVector);
			Trailer.O = Trailer.O - Trailer.X * Kind.Kingpin.X - Trailer.Y * Kind.Kingpin.Y - Trailer.Z * Kind.Kingpin.Z;
			Put(ArtBatch(Kind.Trailer, Kind.TrailerPaintSlot, Paint, Car.Livery), Trailer.ToUE());
			PutWheels(Trailer, Kind.TrailerWheels);
			Lamps(Trailer, Kind.Trailer);
		}
	}
}
// <<< modes
