#include "WbTraffic.h"

#include "WbRailSim.h"   // the core's road busy-ness, through the core module
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbWeather.h"
#include "WbMapData.h"
#include "WbRailAssets.h"
#include "WbRoadSurface.h"   // joins: the road's rise over a level crossing
#include "WbTerrain.h"
#include "WbTrainRender.h"
#include "WbTune.h"
#include "WbLife.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Tasks/Task.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Dom/JsonObject.h"
#include "wb/map.h"
#ifdef WB_HAVE_ROAD_GEOM
#include "wb/road.h"
#endif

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
	/** night5 roads tool: the road surface's drawn traffic lights on the simulation's tick, where WbRoadSurface has SetLightsTick. */
	template <typename TSurface> void WbTrafficSetLightsTick(uint32 Tick)
	{
		if constexpr (requires { TSurface::SetLightsTick(Tick); }) { TSurface::SetLightsTick(Tick); }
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
	// roads-engine: every other road vehicle body the art has (the company's: fleet's rows) as a kind of its own that the
	// town traffic never picks (no years), so the company's vehicles are drawn whatever they are.
	{
		TSet<FName> Have;
		for (const FKind& Kd : Kinds) { Have.Add(Kd.Asset); }
		for (const TPair<FName, FWbAssetInfo>& A : FWbAssets::Get().All())
		{
			if (A.Value.Category != TEXT("roadveh") || Have.Contains(A.Key) || !A.Value.Sidecar.IsValid()) { continue; }
			const FString Id = A.Key.ToString();
			if (Id.StartsWith(TEXT("wheel_")) || Id.EndsWith(TEXT("_trailer")) || Id.EndsWith(TEXT("_rear")) || Id.Contains(TEXT("_load")) || Id.Contains(TEXT("_sign_"))) { continue; }
			double L = 0.0;
			if (!A.Value.Sidecar->TryGetNumberField(TEXT("length"), L) || L < 2.0) { continue; }
			FKind Kd;
			Kd.Asset = A.Key;
			Kd.Length = L;
			Kd.From = 0; Kd.To = -1; Kd.Weight = 0.0f;   // never among the town's ...
			Kd.bBox = !Id.StartsWith(TEXT("car_")) && !Id.StartsWith(TEXT("pod_"));
			// ... unless it is a working lorry, van or coach of an era (art-road: they carry the hauliers', merchants' and coach
			// operators' names): then the streets see a few of them about in their years.
			double Era = 0.0;
			const bool bWorking = Id.StartsWith(TEXT("lorry_")) || Id.StartsWith(TEXT("van_")) || Id.StartsWith(TEXT("coach_"));
			const bool bCar = Id.StartsWith(TEXT("car_")) || Id.StartsWith(TEXT("pod_"));   // art-road's newer town cars (1955, 1984, 2025, 2040)
			if ((bWorking || bCar) && !Id.Contains(TEXT("horse")) && A.Value.Sidecar->TryGetNumberField(TEXT("era"), Era) && Era > 1800.0)
			{
				Kd.From = int32(Era) - (bCar ? 3 : 2);
				Kd.To = int32(Era) + (bCar ? 26 : 28);
				Kd.Weight = bCar ? 2.5f : Id.StartsWith(TEXT("coach_")) ? 0.15f : 0.25f;
				Kd.MaxSpeed = (bCar ? 120.0 : 80.0) / 3.6;
			}
			Kinds.Add(Kd);
		}
	}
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
	// roads-engine: how each kind drives, by what it is and its years (pull-away, comfortable braking, lateral grip).
	for (FKind& Kind : Kinds)
	{
		const FString Name = Kind.Asset.ToString();
		const bool bEarly = Kind.From < 1925, bArtic = Name.Contains(TEXT("artic")), bSteam = Name.Contains(TEXT("steam"));
		if (Name.StartsWith(TEXT("bus_")) || Name.StartsWith(TEXT("coach_")) || Name.StartsWith(TEXT("tram_"))) { Kind.Accel = bEarly ? 0.55 : 0.85; Kind.Brake = 1.5; Kind.Grip = 1.8; }
		else if (Name.StartsWith(TEXT("lorry_"))) { Kind.Accel = bSteam ? 0.35 : bArtic ? 0.5 : 0.7; Kind.Brake = bSteam ? 1.0 : 1.5; Kind.Grip = bArtic ? 1.3 : 1.8; }
		else if (Name.StartsWith(TEXT("van_"))) { Kind.Accel = bEarly ? 0.8 : 1.3; Kind.Brake = 2.0; Kind.Grip = 2.2; }
		else { Kind.Accel = bEarly ? 0.8 : Kind.From < 1950 ? 1.2 : Kind.From < 1985 ? 1.7 : 2.1; Kind.Brake = bEarly ? 1.6 : 2.4; Kind.Grip = 2.5; }
		Kind.FrontY = -Kind.Length * 0.3; Kind.RearY = Kind.Length * 0.3;
		Kind.Wheelbase = Kind.RearY - Kind.FrontY;
		Kind.Nose = Kind.FrontY + Kind.Length * 0.5;
		Kind.Tail = Kind.Length * 0.5 - Kind.FrontY;
		Kind.MaxSteer = FMath::DegreesToRadians(35.0);
		Kind.RollZ = Kind.Height * 0.4;
	}
	const auto Num = [](const TSharedPtr<FJsonObject>& J, const TCHAR* Field, double& Out) { return J.IsValid() && J->TryGetNumberField(Field, Out); };
	const auto ReadPalette = [&Srgb](const TSharedPtr<FJsonObject>& J, TArray<FKind::FPaint>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
		if (!J.IsValid() || !J->TryGetArrayField(TEXT("palette"), Entries)) { return; }
		for (const TSharedPtr<FJsonValue>& V : *Entries)
		{
			const TSharedPtr<FJsonObject>* E = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
			if (!V->TryGetObject(E) || !(*E)->TryGetArrayField(TEXT("pair"), Pair) || Pair->Num() == 0) { continue; }
			FKind::FPaint P;
			double D = 0.0;
			if ((*E)->TryGetNumberField(TEXT("from"), D)) { P.From = int32(D); }
			if ((*E)->TryGetNumberField(TEXT("to"), D)) { P.To = int32(D); }
			if ((*E)->TryGetNumberField(TEXT("weight"), D)) { P.Weight = float(D); }
			const auto Colour = [&Srgb](const TSharedPtr<FJsonValue>& C, FLinearColor& Into)
			{
				const TArray<TSharedPtr<FJsonValue>>& RGB = C->AsArray();
				if (RGB.Num() < 3) { return false; }
				Into = Srgb(uint8(RGB[0]->AsNumber()), uint8(RGB[1]->AsNumber()), uint8(RGB[2]->AsNumber()));
				return true;
			};
			if (!Colour((*Pair)[0], P.A)) { continue; }
			P.B = P.A;
			P.bTwo = Pair->Num() > 1 && Colour((*Pair)[1], P.B);
			Out.Add(P);
		}
	};
	const auto Slots = [](const TSharedPtr<FJsonObject>& J, FName& A, FName& B)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		FString One;
		if (J->TryGetArrayField(TEXT("paint_slots"), List) && List->Num() > 0)
		{
			A = FName(*(*List)[0]->AsString());
			if (List->Num() > 1) { B = FName(*(*List)[1]->AsString()); }
		}
		else if (J->TryGetStringField(TEXT("paint_slot"), One)) { A = FName(*One); }
	};
	int32 WithArt = 0, WithAxles = 0, WithPalette = 0;
	for (FKind& Kind : Kinds)
	{
		const FWbAssetInfo* Info = FWbAssets::Get().Find(Kind.Asset);
		if (!Info || !Info->Sidecar.IsValid()) { continue; }
		const TSharedPtr<FJsonObject>& J = Info->Sidecar;
		Kind.bArt = true;
		++WithArt;
		double V = 0.0;
		if (Num(J, TEXT("length"), V)) { Kind.Length = V; }
		if (Num(J, TEXT("width"), V)) { Kind.Width = V; }
		if (Num(J, TEXT("height"), V)) { Kind.Height = V; }
		if (Num(J, TEXT("max_speed_kmh"), V)) { Kind.MaxSpeed = V / 3.6; }
		Slots(J, Kind.PaintSlot, Kind.PaintSlot2);
		ReadPalette(J, Kind.Palette);
		WithPalette += Kind.Palette.Num() > 0 ? 1 : 0;
		const FString Name = Kind.Asset.ToString();
		if (Kind.Palette.Num() == 0)
		{
			const TArray<FLinearColor>& Old = Name.StartsWith(TEXT("bus_")) ? BusPalette : Name.StartsWith(TEXT("pod_")) ? PodPalette
				: Kind.From < 1945 ? EarlyPalette : Kind.From >= 1988 ? LatePalette : CarPalette;
			for (const FLinearColor& C : Old) { FKind::FPaint P; P.A = P.B = C; Kind.Palette.Add(P); }
		}
		Wheels(*Info, Kind.Wheels);
		for (const FWbAssetPart& P : Info->Parts)
		{
			// modes (engine C): the load as parts; roads-engine: each for the cargoes it lists (none listed: any load)
			if (P.Kind == TEXT("cargo"))
			{
				FKind::FWheel C; C.Mesh = P.Mesh; C.At = P.At;
				const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
				if (P.Json.IsValid() && P.Json->TryGetArrayField(TEXT("cargo"), List)) { for (const TSharedPtr<FJsonValue>& Item : *List) { C.Cargoes.Add(FName(*Item->AsString())); } }
				Kind.Cargo.Add(C);
			}
			else if (P.Kind == TEXT("livery"))
			{
				FKind::FSign Sg; Sg.Mesh = P.Mesh; Sg.At = P.At;
				FString Group; double Wt = 1.0;
				if (P.Json.IsValid()) { P.Json->TryGetStringField(TEXT("group"), Group); P.Json->TryGetNumberField(TEXT("weight"), Wt); P.Json->TryGetBoolField(TEXT("optional"), Sg.bOptional); }
				Sg.Group = FName(*Group); Sg.Weight = float(Wt);
				Kind.Signs.Add(Sg);
			}
		}
		// The axles: the sidecar's numbers (art-road, quality pass), else the steering wheels' and the rearmost wheels' Y.
		double NoseY = -Kind.Length * 0.5, TailY = Kind.Length * 0.5;
		const TSharedPtr<FJsonObject>* Bounds = nullptr;
		if (J->TryGetObjectField(TEXT("bounds"), Bounds))
		{
			FVector Min, Max;
			if (Vec(*Bounds, TEXT("min"), Min) && Vec(*Bounds, TEXT("max"), Max)) { NoseY = Min.Y; TailY = Max.Y; }
		}
		double FrontY = 0.0, RearY = 0.0;
		bool bFront = Num(J, TEXT("front_axle_y"), FrontY), bRear = Num(J, TEXT("rear_axle_y"), RearY);
		if (bFront && bRear) { ++WithAxles; }
		if (!bFront || !bRear)
		{
			double MinY = 1e9, MaxY = -1e9;
			for (const FKind::FWheel& W : Kind.Wheels) { MinY = FMath::Min(MinY, W.At.Y); MaxY = FMath::Max(MaxY, W.At.Y); }
			if (Kind.Wheels.Num() >= 2 && MaxY - MinY > 0.5) { if (!bFront) { FrontY = MinY; } if (!bRear) { RearY = MaxY; } bFront = bRear = true; }
		}
		if (bFront && bRear && RearY - FrontY > 0.5) { Kind.FrontY = FrontY; Kind.RearY = RearY; }
		Kind.Wheelbase = Kind.RearY - Kind.FrontY;
		Kind.Nose = FMath::Max(Kind.FrontY - NoseY, 0.2);
		Kind.Tail = FMath::Max(TailY - Kind.FrontY, Kind.Wheelbase + 0.2);
		if (Num(J, TEXT("max_steer_deg"), V)) { Kind.MaxSteer = FMath::DegreesToRadians(FMath::Clamp(V, 10.0, 60.0)); }
		if (Num(J, TEXT("roll_z"), V)) { Kind.RollZ = V; } else { Kind.RollZ = Kind.Height * 0.4; }
		FString Trailer;
		if (J->TryGetStringField(TEXT("trailer"), Trailer) && Vec(J, TEXT("hitch"), Kind.Hitch))
		{
			if (const FWbAssetInfo* T = FWbAssets::Get().Find(FName(*Trailer)); T && T->Sidecar.IsValid() && (Vec(T->Sidecar, TEXT("kingpin"), Kind.Kingpin) || Vec(T->Sidecar, TEXT("hitch"), Kind.Kingpin)))
			{
				Kind.Trailer = FName(*Trailer);
				Wheels(*T, Kind.TrailerWheels);
				Slots(T->Sidecar, Kind.TrailerPaintSlot, Kind.TrailerPaintSlot2);
				double TL = 10.0, TTail = 5.0, TRear = 0.0;
				Num(T->Sidecar, TEXT("length"), TL);
				TTail = TL * 0.5;
				const TSharedPtr<FJsonObject>* TB = nullptr;
				if (T->Sidecar->TryGetObjectField(TEXT("bounds"), TB)) { FVector Min, Max; if (Vec(*TB, TEXT("min"), Min) && Vec(*TB, TEXT("max"), Max)) { TTail = Max.Y; } }
				if (!Num(T->Sidecar, TEXT("rear_axle_y"), TRear))
				{
					// the middle of its axle group
					double Sum = 0.0; int32 N = 0;
					for (const FKind::FWheel& W : Kind.TrailerWheels) { Sum += W.At.Y; ++N; }
					TRear = N > 0 ? Sum / N : TTail - 2.5;
				}
				Kind.TrailerRearY = TRear;
				// The tail from the front axle: to the hitch, then the trailer from its kingpin to its tail.
				Kind.Tail = FMath::Max(Kind.Tail, (Kind.Hitch.Y - Kind.FrontY) + (TTail - Kind.Kingpin.Y));
			}
		}
	}
	KindIndex.Reset();
	for (int32 KI = 0; KI < Kinds.Num(); ++KI) { KindIndex.Add(Kinds[KI].Asset, KI); }
	UE_LOG(LogWb, Display, TEXT("LogWb: traffic: %d kinds (%d of them the company's only), %d with art: %d with their axles in the sidecar, %d with their own palette"), Kinds.Num(), Kinds.Num() - 21, WithArt, WithAxles, WithPalette);
	UE_LOG(LogWb, Display, TEXT("LogWb: traffic: %d kinds of road vehicle, %d drawn as their art (the others as boxes of their size)"), Kinds.Num(), WithArt);
}

const FWbTraffic::FKind::FPaint* FWbTraffic::FKind::PaintFor(int32 InYear, uint8 Pick) const
{
	// The entries of its years, by weight; out of its years every entry (a kind kept a little past its palette's end).
	float Total = 0.0f;
	for (const FPaint& P : Palette) { if (InYear >= P.From && InYear <= P.To) { Total += P.Weight; } }
	const bool bAny = Total <= 0.0f;
	if (bAny) { for (const FPaint& P : Palette) { Total += P.Weight; } }
	if (Total <= 0.0f) { return nullptr; }
	float X = (float(Pick) + 0.5f) / 256.0f * Total;
	for (const FPaint& P : Palette)
	{
		if (!bAny && (InYear < P.From || InYear > P.To)) { continue; }
		X -= P.Weight;
		if (X <= 0.0f) { return &P; }
	}
	return &Palette.Last();
}

void FWbTraffic::Rebuild(const wb::Map& Rails, const FWbMapData& Map, TFunctionRef<bool(int32 X, int32 Y)> HasTrack)
{
	JunctionKinds.Reset();   // night5 roads tool: a junction's kind follows its roads
	bBusyDirty = true;
	for (FCar& Car : Cars) { HideParked(Car); }
	for (FCar& Car : CourtCars) { HideParked(Car); }
	Net.Build(Rails, Map, HasTrack);
	OnTile.SetNum(Net.Tiles().Num());
	Cars.Reset();
	CourtCars.Reset();
	CourtsSeen = nullptr;
	Boxes.Reset();
	KerbsTaken.Reset();
	PopulatedFor = 0;
	bBuilt = true;
	StaticDirtyFrames = 3;
	int32 Crossings = 0;
	for (const FWbRoadTile& T : Net.Tiles()) { Crossings += T.bCrossing ? 1 : 0; }
	UE_LOG(LogWb, Display, TEXT("LogWb: traffic: the road net (%s): %d road tiles, %d level crossings"), Net.IsFromCore() ? TEXT("the simulation's roads") : TEXT("the map's lanes"), Net.Tiles().Num(), Crossings);
}

void FWbTraffic::AssignTownTiles(int32 NumReal)
{
	// As the core counts a town's roads (docs/core/api.md 17.7): within its reach, and nearer to it than to any other.
	// One pass over the road tiles with the towns in 512 m cells; what no town reaches goes to a square kilometre of
	// country road, a "town" of its own for the through traffic between the towns.
	const TArray<FWbRoadTile>& Tiles = Net.Tiles();
	Towns.SetNum(FMath::Min(NumReal, Towns.Num()));
	RealTowns = Towns.Num();
	TMap<FIntPoint, TArray<int32, TInlineAllocator<4>>> Cells;
	for (int32 T = 0; T < Towns.Num(); ++T)
	{
		Towns[T].Tiles.Reset();
		Towns[T].Kerbs.Reset();
		Cells.FindOrAdd(FIntPoint(FMath::FloorToInt32(Towns[T].Centre.X / 512.0), FMath::FloorToInt32(Towns[T].Centre.Y / 512.0))).Add(T);
	}
	TMap<FIntPoint, int32>& Country = CountrySquares;
	Country.Reset();
	for (int32 I = 0; I < Tiles.Num(); ++I)
	{
		const FWbRoadTile& R = Tiles[I];
		if (R.Class == 0) { continue; }   // a dead entry (its road was taken up)
		const FVector2D C = R.Centre();
		const FIntPoint Cell(FMath::FloorToInt32(C.X / 512.0), FMath::FloorToInt32(C.Y / 512.0));
		int32 Best = INDEX_NONE;
		double BestD = 0.0;
		for (int32 OY = -1; OY <= 1; ++OY)
		{
			for (int32 OX = -1; OX <= 1; ++OX)
			{
				const TArray<int32, TInlineAllocator<4>>* In = Cells.Find(Cell + FIntPoint(OX, OY));
				if (!In) { continue; }
				for (const int32 T : *In)
				{
					const double D = FVector2D::DistSquared(C, Towns[T].Centre);
					if (D <= FMath::Square(Towns[T].Radius) && (Best == INDEX_NONE || D < BestD)) { Best = T; BestD = D; }
				}
			}
		}
		const bool bStraight = R.Edges == (1 | 4) || R.Edges == (2 | 8);
		if (Best != INDEX_NONE)
		{
			Towns[Best].Tiles.Add(I);
			if (bStraight && R.Class >= 2 && !R.bCrossing && !R.bDeck) { Towns[Best].Kerbs.Add(I); }
			continue;
		}
		const FIntPoint Square(FMath::FloorToInt32(C.X / 1024.0), FMath::FloorToInt32(C.Y / 1024.0));
		int32* Found = Country.Find(Square);
		if (!Found)
		{
			FTown Made;
			Made.bCountry = true;
			Made.Centre = FVector2D((Square.X + 0.5) * 1024.0, (Square.Y + 0.5) * 1024.0);
			Made.Radius = 1.0e7;   // through traffic: it goes where the roads go
			Found = &Country.Add(Square, Towns.Add(MoveTemp(Made)));
		}
		Towns[*Found].Tiles.Add(I);
	}
}

void FWbTraffic::AssignTile(int32 I)
{
	const FWbRoadTile& R = Net.Tiles()[I];
	const FVector2D C = R.Centre();
	int32 Best = INDEX_NONE;
	double BestD = 0.0;
	for (int32 T = 0; T < RealTowns && T < Towns.Num(); ++T)
	{
		const double D = FVector2D::DistSquared(C, Towns[T].Centre);
		if (D <= FMath::Square(Towns[T].Radius) && (Best == INDEX_NONE || D < BestD)) { Best = T; BestD = D; }
	}
	const bool bStraight = R.Edges == (1 | 4) || R.Edges == (2 | 8);
	if (Best != INDEX_NONE)
	{
		Towns[Best].Tiles.Add(I);
		if (bStraight && R.Class >= 2 && !R.bCrossing && !R.bDeck) { Towns[Best].Kerbs.Add(I); }
		return;
	}
	const FIntPoint Square(FMath::FloorToInt32(C.X / 1024.0), FMath::FloorToInt32(C.Y / 1024.0));
	int32* Found = CountrySquares.Find(Square);
	if (!Found)
	{
		FTown Made;
		Made.bCountry = true;
		Made.Centre = FVector2D((Square.X + 0.5) * 1024.0, (Square.Y + 0.5) * 1024.0);
		Made.Radius = 1.0e7;
		Found = &CountrySquares.Add(Square, Towns.Add(MoveTemp(Made)));
	}
	Towns[*Found].Tiles.Add(I);
}

void FWbTraffic::OnRoadsPatched(const wb::Map& Rails, const FWbMapData& Map, const TSet<FIntPoint>& Changed, TFunctionRef<bool(int32 X, int32 Y)> HasTrack)
{
	JunctionKinds.Reset();   // night5 roads tool: a junction's kind follows its roads
	if (!bBuilt) { return; }
	const double T0 = FPlatformTime::Seconds();
	const int32 Before = Net.Tiles().Num();
	TSet<int32> Known;
	for (const FIntPoint& P : Changed) { const int32 I = Net.IndexAt(P.X, P.Y); if (I != INDEX_NONE) { Known.Add(I); } }
	if (!Net.Patch(Rails, Changed, HasTrack)) { OnRoadsChanged(Rails, Map, HasTrack); return; }
	const TArray<FWbRoadTile>& Tiles = Net.Tiles();
	OnTile.SetNum(Tiles.Num());
	// New tiles join their town (or a country square); tiles of the changed set that were already roads keep theirs.
	for (int32 I = Before; I < Tiles.Num(); ++I) { if (Towns.Num() > 0) { AssignTile(I); } }
	for (const FIntPoint& P : Changed) { const int32 I = Net.IndexAt(P.X, P.Y); if (I != INDEX_NONE) { Known.Add(I); } }
	// Only the vehicles with a step on a changed tile: a step that no longer leads the way it did ends the plan there (it
	// plans again); one standing on such a step leaves (its road was taken up under it).
	const auto Valid = [&Tiles](const FStep& St) { if (St.Bridge != 0) { return true; } if (!Tiles.IsValidIndex(St.Tile)) { return false; } const FWbRoadTile& T = Tiles[St.Tile]; return T.Class != 0 && (T.Edges & (1 << St.In)) != 0 && (St.Out == St.In || (T.Edges & (1 << St.Out)) != 0); };
	int32 Dropped = 0, Replanned = 0;
	for (int32 I = Cars.Num() - 1; I >= 0; --I)
	{
		FCar& Car = Cars[I];
		bool bTouch = false;
		for (const FStep& St : Car.Path) { if (Known.Contains(St.Tile)) { bTouch = true; break; } }
		if (!bTouch) { continue; }
		if (Car.Path.Num() == 0 || !Valid(Car.Path[0]) || (Car.State == ECar::Parked && Car.Kerb != INDEX_NONE && Tiles[Car.Path[0].Tile].Degree() != 2))
		{
			if (Car.BoxTile != INDEX_NONE) { if (FJunctionBox* B = Boxes.Find(Car.BoxTile)) { B->Waiting.Remove(I); B->Inside.Remove(I); } }
			if (Car.Kerb != INDEX_NONE) { KerbsTaken.Remove(Car.Kerb); }
			HideParked(Car);
			Cars.RemoveAt(I, EAllowShrinking::No);
			++Dropped;
			// indices of the cars after it moved down by one: the boxes hold indices
			for (TPair<int32, FJunctionBox>& Pair : Boxes)
			{
				for (int32& J : Pair.Value.Waiting) { if (J > I) { --J; } }
				for (int32& J : Pair.Value.Inside) { if (J > I) { --J; } }
			}
			continue;
		}
		if (Car.Path[0].Bridge == 0) { Car.Path[0] = MakeStep(Car.Path[0].Tile, Car.Path[0].In, Car.Path[0].Out, Car.MLane); }   // (night5: its own motorway lane; a deck's step kept)
		for (int32 K = 1; K < Car.Path.Num(); ++K)
		{
			if (!Valid(Car.Path[K])) { Car.Path.SetNum(K); ++Replanned; break; }
			if (Car.Path[K].Bridge == 0) { Car.Path[K] = MakeStep(Car.Path[K].Tile, Car.Path[K].In, Car.Path[K].Out, Car.MLane); }   // its length (a lane narrowed or widened)
		}
		for (int32 K = 0; K < Car.Path.Num(); ++K) { FillStep(Car, K); }
		Car.S = FMath::Min(Car.S, double(Car.Path[0].Len));
	}
	const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	static int32 Logged = 0;
	if (Ms > 2.0 || ++Logged % 50 == 1)
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: traffic: %d road tiles changed (net patched): %d vehicles took another way, %d taken off, %.2f ms"), Changed.Num(), Replanned, Dropped, Ms);
	}
}

void FWbTraffic::OnRoadsChanged(const wb::Map& Rails, const FWbMapData& Map, TFunctionRef<bool(int32 X, int32 Y)> HasTrack)
{
	JunctionKinds.Reset();   // night5 roads tool: a junction's kind follows its roads
	bBusyDirty = true;
	// rail (chunks)
	if (!bBuilt) { return; }
	const double T0 = FPlatformTime::Seconds();
	// Every step a car holds by its tile's place, so it can be found again in the new net.
	const TArray<FWbRoadTile> Old = Net.Tiles();
	Net.Build(Rails, Map, HasTrack);
	OnTile.SetNum(Net.Tiles().Num());
	const TArray<FWbRoadTile>& Tiles = Net.Tiles();
	const auto Remap = [&](FStep& St, int32 MLane) -> bool
	{
		if (!Old.IsValidIndex(St.Tile)) { return false; }
		const int32 T = Net.IndexAt(Old[St.Tile].X, Old[St.Tile].Y);
		if (T == INDEX_NONE || (Tiles[T].Edges & (1 << St.In)) == 0 || (St.Out != St.In && (Tiles[T].Edges & (1 << St.Out)) == 0)) { return false; }
		St = MakeStep(T, St.In, St.Out, MLane);
		return true;
	};
	int32 Dropped = 0;
	Boxes.Reset();   // every car asks again for the box ahead of it
	KerbsTaken.Reset();
	for (int32 I = Cars.Num() - 1; I >= 0; --I)
	{
		FCar& Car = Cars[I];
		Car.bGranted = false;
		Car.BoxTile = INDEX_NONE;
		bool bOk = Car.Path.Num() > 0 && Remap(Car.Path[0], Car.MLane);
		for (int32 K = 1; bOk && K < Car.Path.Num(); ++K) { if (!Remap(Car.Path[K], Car.MLane)) { Car.Path.SetNum(K); break; } }
		for (FStep& B : Car.Behind) { if (!Remap(B, Car.MLane)) { B = FStep(); } }
		if (!bOk)
		{
			HideParked(Car);
			Cars.RemoveAt(I, EAllowShrinking::No);
			++Dropped;
			continue;
		}
		if (Car.Kerb != INDEX_NONE) { Car.Kerb = Car.Path[0].Tile * 4 + (Car.Kerb & 3); KerbsTaken.Add(Car.Kerb); }
	}
	AssignTownTiles(RealTowns);
	StaticDirtyFrames = 3;
	UE_LOG(LogWb, Display, TEXT("LogWb: traffic: the roads changed: %d road tiles, %d vehicles kept, %d taken off, %.2f ms"),
		Tiles.Num(), Cars.Num(), Dropped, (FPlatformTime::Seconds() - T0) * 1000.0);
}

// ---- Lane steps (roads-engine) ------------------------------------------------------------------------------

FWbTraffic::FStep FWbTraffic::MakeStep(int32 Tile, int32 In, int32 Out, int32 MLane) const
{
	FStep St;
	St.Tile = Tile;
	St.In = uint8(In);
	St.Out = uint8(Out);
	const FWbRoadTile& T = Net.Tiles()[Tile];
	St.Cls = T.Class;
#ifdef WB_HAVE_ROAD_GEOM
	if (bCoreLanes && MapNow)
	{
		// The core's step through the tile; its length and radius are the core's once FillStep knows its neighbours.
		const wb::Map& M = MapNow->map;
		St.Core = wb::RoadStep();
		St.Core.tile = M.tile_index(T.X, T.Y);
		St.CoreTile = St.Core.tile;
		St.Core.entry = uint8(In);
		St.Core.exit = uint8(Out);
		St.Core.move = wb::road_move_of(uint8(In), uint8(Out));
		St.Core.len = wb::kMoveLenMm[St.Core.move];
		if (T.bDeck) { St.Core.deck_mm = int32(T.DeckZ * 1000.0f); }
		St.Lane = LaneOf(T.Class, T.Surface, MLane);
		St.Len = float(St.Core.len) / 1000.0f;
		St.Radius = St.Core.move == wb::kMoveStraight ? 1e6f : 4.0f;
		St.bFilled = false;
		RoundaboutStep(St);
		return St;
	}
#endif
	St.Len = float(Net.WayLength(T, In, Out));
	St.Radius = float(Net.WayMinRadius(T, In, Out));
	St.bFilled = true;
	return St;
}

float FWbTraffic::LaneOf(uint8 Cls, uint8 Surface, int32 MLane) const
{
#ifdef WB_HAVE_ROAD_GEOM
	if (Cls >= 5)
	{
		// A motorway (its surface the generation): the lane the car keeps, 0 the outer one (docs/core/api.md 24.6).
		const int32 Gen = FMath::Clamp(int32(Surface), 0, 3);
		return float(wb::motorway_lane_offset_mm(Gen, FMath::Clamp(MLane, 0, wb::kMotorwayLanes[Gen] - 1))) / 1000.0f;
	}
	return float(FWbRailSim::RoadLaneOffsetM(Surface, Cls, Year > 0 ? Year : 1950));
#else
	(void)MLane;
	FWbRoadTile T; T.Class = Cls; T.Surface = Surface; T.Edges = 1 | 4;
	return float(FWbRoadNet::LaneOffset(T));
#endif
}

void FWbTraffic::FillStep(FCar& Car, int32 K) const
{
#ifdef WB_HAVE_ROAD_GEOM
	if (!bCoreLanes || !MapNow || !Car.Path.IsValidIndex(K)) { return; }
	FStep& St = Car.Path[K];
	const wb::RoadStep* Prev = K > 0 ? &Car.Path[K - 1].Core : (Car.Behind[0].Tile != INDEX_NONE ? &Car.Behind[0].Core : nullptr);
	const wb::RoadStep* Next = K + 1 < Car.Path.Num() ? &Car.Path[K + 1].Core : nullptr;
	FWbRailSim::RoadFillStep(MapNow->map, Prev, St.Core, Next, FMath::RoundToInt32(St.Lane * 1000.0f));
	St.Len = FMath::Max(float(St.Core.len) / 1000.0f, 0.05f);
	St.Radius = St.Core.rmin_mm > 0 ? float(St.Core.rmin_mm) / 1000.0f : 1e6f;
	St.bFilled = Next != nullptr;
	RoundaboutStep(St);
#else
	(void)Car; (void)K;
#endif
}

void FWbTraffic::LanePoint(const FStep& St, double S, FVector2D& OutPos, FVector2D& OutDir, double& OutCurv, bool* bOutReverse, double* OutZ) const
{
	if (bOutReverse) { *bOutReverse = false; }
	if (OutZ) { *OutZ = -1e9; }
#ifdef WB_HAVE_ROAD_GEOM
	if (bCoreLanes && MapNow)
	{
		wb::present::RoadLanePoint Pt;
		// (a roundabout's step: the core's point at the same fraction of the simulation's step, which it draws on the ring)
		const double Along = St.bRb ? FMath::Clamp(S / FMath::Max(double(St.Len), 0.01), 0.0, 1.0) * double(St.Core.len) : FMath::Clamp(S, 0.0, double(St.Len)) * 1000.0;
		FWbRailSim::RoadLaneAt(MapNow->map, St.Core, Along, double(St.Lane), Pt);
		OutPos = FVector2D(Pt.x, Pt.y);
		OutDir = FVector2D(Pt.hx, Pt.hy).GetSafeNormal();
		if (OutDir.IsNearlyZero()) { OutDir = FVector2D(1, 0); }
		OutCurv = Pt.curvature;
		if (bOutReverse) { *bOutReverse = Pt.reverse; }
		if (OutZ) { *OutZ = Pt.z; }
		return;
	}
#endif
	Net.WayPointK(Net.Tiles()[St.Tile], St.In, St.Out, S, OutPos, OutDir, OutCurv);
}

void FWbTraffic::RoundaboutStep(FStep& St) const
{
	St.bRb = false;
#ifdef WB_HAVE_ROAD_GEOM
	if (!bCoreLanes || !MapNow || St.Bridge != 0) { return; }
	const double L = FWbRailSim::RoadRoundaboutLenM(MapNow->map, St.Core, double(St.Lane));
	if (L <= 0.0) { return; }
	St.bRb = true;
	St.Len = float(L);
	St.Radius = FMath::Min(St.Radius, 7.5f);   // the ring's lane (and the easy bends onto and off it): taken at a ring's speed
#endif
}

uint8 FWbTraffic::JunctionKindOf(int32 Tile) const
{
#ifdef WB_HAVE_ROAD_GEOM
	if (!MapNow || !Net.Tiles().IsValidIndex(Tile)) { return 0; }
	if (const uint8* Known = JunctionKinds.Find(Tile)) { return *Known; }
	const FWbRoadTile& T = Net.Tiles()[Tile];
	const uint8 K = T.Degree() >= 3 && !T.bCrossing ? uint8(FWbRailSim::RoadJunctionKind(MapNow->map, T.X, T.Y)) : 0;
	JunctionKinds.Add(Tile, K);
	return K;
#else
	(void)Tile;
	return 0;
#endif
}

bool FWbTraffic::RoundaboutClear(int32 Tile, const FCar& Car, int32 In, const TArray<int32, TInlineAllocator<8>>& Inside) const
{
	// Clockwise seen from above (keep left): the ring comes towards the way in from the arm before it (counter-clockwise).
	// A vehicle on the ring (or let on from another arm) within 100 degrees before this way in, or less than 25 degrees past
	// it, holds the line. Angles from the junction tile's middle, as the core draws the ring (7.5 m lane round a 4 m island).
	const FWbRoadTile& T = Net.Tiles()[Tile];
	const FVector2D C = T.Centre();
	const auto WayIn = [](int32 Edge) { const FVector2D O = -Inward(Edge); return FMath::Atan2(O.Y, O.X) - PI / 6.0; };
	const double Mine = WayIn(In);
	for (const int32 J : Inside)
	{
		if (!Cars.IsValidIndex(J) || &Cars[J] == &Car || Cars[J].Path.Num() == 0) { continue; }
		const FCar& O = Cars[J];
		double Theta = 0.0;
		if (O.Path[0].Tile == Tile && O.Path[0].Bridge == 0) { const FVector2D R = O.Front - C; Theta = FMath::Atan2(R.Y, R.X); }
		else if (O.Path.Num() > 1 && O.Path[1].Tile == Tile && O.Path[1].Bridge == 0) { Theta = WayIn(O.Path[1].In); }
		else { continue; }   // on its way off the ring
		const double Up = FMath::Fmod(Theta - Mine + 4.0 * PI, 2.0 * PI);   // how far before this way in it is (it comes clockwise)
		if (Up < FMath::DegreesToRadians(100.0) || Up > FMath::DegreesToRadians(335.0)) { return false; }
	}
	return true;
}

bool FWbTraffic::Conflict(const FWbRoadTile& T, int32 InA, int32 OutA, int32 InB, int32 OutB) const
{
#ifdef WB_HAVE_ROAD_GEOM
	if (bCoreLanes && MapNow) { return FWbRailSim::RoadMovementsConflict(MapNow->map.tile(T.X, T.Y).road, uint8(InA), uint8(OutA), uint8(InB), uint8(OutB)); }
#endif
	return Net.WaysConflict(T, InA, OutA, InB, OutB);
}

bool FWbTraffic::NextStep(FCar& Car, FStep& Out)
{
	const FStep& Last = Car.Path.Last();
#ifdef WB_HAVE_ROAD_GEOM
	if (bCoreLanes && MapNow)
	{
		// The core's walker: every way on from the last step's exit. Straight on is judged by heading (a diagonal goes on as
		// a diagonal), the rest by the same tastes as the tile net (into lanes seldom, dead ends now and then, the busier road).
		const wb::Map& M = MapNow->map;
		wb::present::RoadStepList List;
		FWbRailSim::RoadNextSteps(M, Last.Core, List);
		if (List.n == 0) { return false; }
		const auto Heading = [](uint8 In, uint8 Exit) { return In == Exit ? -Inward(In) : (EdgeMid(Exit) - EdgeMid(In)).GetSafeNormal(); };
		const FVector2D Was = Heading(Last.In, Last.Out);
		const FTown* Town = Towns.IsValidIndex(Car.Town) ? &Towns[Car.Town] : nullptr;
		float W[4] = { 0, 0, 0, 0 };
		int32 Tiles[4] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
		float Total = 0.0f;
		for (int32 I = 0; I < List.n; ++I)
		{
			const wb::RoadStep& C = List.v[I];
			const int32 Tile = Net.IndexAt(M.tile_x(C.tile), M.tile_y(C.tile));
			if (C.bridge != 0)
			{
				// Onto a bridge, along it, off it: always (a bridge goes somewhere); the tile under may have no road at all.
				// night5 roads tool: a slip road's link carries its index in Map::road_links (it was checked against the
				// bridges, so a road whose only way on is a link had no next step and its cars drove off its end, across fields).
				if (C.move == wb::kMoveLink ? C.bridge > M.road_links.size() : C.bridge > M.road_bridges.size()) { continue; }
				Tiles[I] = Tile;
				W[I] = 6.0f;
				Total += W[I];
				continue;
			}
			if (Tile == INDEX_NONE) { continue; }
			Tiles[I] = Tile;
			const FWbRoadTile& T = Net.Tiles()[Tile];
			float Wt = FVector2D::DotProduct(Was, Heading(C.entry, C.exit)) > 0.85 ? 4.0f : 1.5f;
			if (C.entry == C.exit) { Wt = 0.05f; }   // turning round: only when there is no other way
			const int32 Beyond = Net.Beyond(Tile, C.exit);
			if (C.entry != C.exit)
			{
				if (Beyond == INDEX_NONE) { continue; }   // never off the map's edge
				const FWbRoadTile& N = Net.Tiles()[Beyond];
				if (N.Class < T.Class) { Wt *= 0.3f; }
				if (N.Degree() == 1) { Wt *= 0.25f; }
				if (Town && FVector2D::Distance(N.Centre(), Town->Centre) > Town->Radius * 1.15) { Wt *= 0.15f; }
				if (BusyMap.Num() > 0) { Wt *= FMath::Clamp((float(BusyOf(Beyond)) + 10.0f) / (float(BusyOf(Tile)) + 10.0f), 0.15f, 2.5f); }
			}
			W[I] = Wt;
			Total += Wt;
		}
		if (Total <= 0.0f) { return false; }
		float Pick = Rand01(Car.Rng) * Total;
		int32 Chosen = -1;
		for (int32 I = 0; I < List.n; ++I) { Pick -= W[I]; if (W[I] > 0.0f && Pick <= 0.0f) { Chosen = I; break; } }
		if (Chosen < 0) { for (int32 I = List.n - 1; I >= 0; --I) { if (W[I] > 0.0f) { Chosen = I; break; } } }
		// The walker's own step (a bridge's index and deck height kept), its class and lane from its road.
		const wb::RoadStep& C = List.v[Chosen];
		const wb::u16 Road = C.bridge != 0 ? (C.move == wb::kMoveLink ? M.road_links[C.bridge - 1u].road : M.road_bridges[C.bridge - 1u].road) : M.tile(M.tile_x(C.tile), M.tile_y(C.tile)).road;
		Out = FStep();
		Out.Tile = Tiles[Chosen];
		Out.In = C.entry;
		Out.Out = C.exit;
		Out.Core = C;
		Out.CoreTile = C.tile;
		Out.Bridge = C.bridge;
		Out.Cls = wb::road_class(Road);
		Out.Lane = LaneOf(Out.Cls, wb::road_surface(Road), Car.MLane);
		Out.Len = float(C.len) / 1000.0f;
		Out.Radius = C.move == wb::kMoveStraight ? 1e6f : 4.0f;
		Out.bFilled = false;
		RoundaboutStep(Out);
		return true;
	}
#endif
	const int32 Next = Net.Beyond(Last.Tile, Last.Out);
	if (Next == INDEX_NONE) { return false; }
	const int32 In = Opposite(Last.Out);
	Out = MakeStep(Next, In, ChooseOut(Car, Next, In), Car.MLane);
	return true;
}

void FWbTraffic::StartAt(FCar& Car, int32 Tile, int32 In, int32 Out, double S)
{
	Car.Path.Reset();
	Car.Path.Add(MakeStep(Tile, In, Out, Car.MLane));   // night5: on a motorway in its own lane (not the outer one, then eased over)
	Car.Behind[0] = Car.Behind[1] = FStep();
	FillStep(Car, 0);
	Car.S = FMath::Clamp(S, 0.0, double(Car.Path[0].Len));
	Car.Speed = 0.0;
	Car.Accel = 0.0;
	Car.bGranted = false;
	Car.BoxTile = INDEX_NONE;
	Car.Waited = 0.0f;
	Car.Stood = 0.0f;
	// The axles laid along the lane (the rear one straight behind the front).
	const FKind& Kind = Kinds[Car.Kind];
	FVector2D P, D;
	double K = 0.0;
	LanePoint(Car.Path[0], Car.S, P, D, K);
	const FVector2D Left(-D.Y, D.X);
	Car.Front = P + Left * Car.Lat;
	Car.Rear = Car.Front - D * Kind.Wheelbase;
	const FVector2D Pin = Car.Rear + D * (Kind.RearY - Kind.Hitch.Y);
	Car.TRear = Pin - D * FMath::Max(Kind.TrailerRearY - Kind.Kingpin.Y, 1.0);
	Car.Steer = 0.0f;
	PoseBody(Car);
	Car.WasPos = Car.Pos; Car.WasDir = Car.Dir; Car.WasTPos = Car.TPos; Car.WasTDir = Car.TDir;
	Car.WasSteer = Car.Steer; Car.WasPitch = Car.Pitch = 0.0f; Car.WasRoll = Car.Roll = 0.0f;
}

void FWbTraffic::PlanAhead(FCar& Car, double Need)
{
	if (Car.Path.Num() == 0) { return; }
	// Until the last step planned starts beyond what it needs: every step it can reach then has the step after it known,
	// so its length and radius are the core's own (a fillet's share depends on the turn after it).
	double Have = double(Car.Path[0].Len) - Car.S;
	for (int32 K = 1; K < Car.Path.Num(); ++K) { Have += Car.Path[K].Len; }
	while (Car.Path.Num() < 8 && Have - Car.Path.Last().Len < Need)
	{
		FStep Next;
		if (!NextStep(Car, Next)) { break; }   // the map's edge
		Car.Path.Add(Next);
		const int32 K = Car.Path.Num() - 2;
		const float WasLen = Car.Path[K].Len;
		FillStep(Car, K);
		Have += double(Car.Path[K].Len - WasLen) + Next.Len;
	}
}

void FWbTraffic::SampleAhead(const FCar& Car, double S, FVector2D& OutPos, FVector2D& OutDir, double& OutCurv, bool* bOutReverse, double* OutDeckZ) const
{
	int32 K = 0;
	while (K < Car.Path.Num() - 1 && S > Car.Path[K].Len) { S -= Car.Path[K].Len; ++K; }
	const FStep& St = Car.Path[K];
	double Z = -1e9;
	LanePoint(St, S, OutPos, OutDir, OutCurv, bOutReverse, &Z);
	if (OutDeckZ) { *OutDeckZ = St.Bridge != 0 ? Z : -1e9; }
	// Past the step it is on, where the next has another lane offset: where it would be with its own offset kept (it is
	// eased over once it gets there), so nothing jumps sideways at the boundary.
	if (K > 0 && FMath::Abs(Car.Path[0].Lane - St.Lane) > 0.05f) { OutPos += FVector2D(-OutDir.Y, OutDir.X) * double(Car.Path[0].Lane - St.Lane); }
	// Off the end of a plan that could not go on (the map's edge): straight on.
	if (S > St.Len) { OutPos += OutDir * (S - St.Len); }
}

void FWbTraffic::Settle(FCar& Car, double FromS, double ToS)
{
	// The front axle runs on the lane (and its kerb offset); the rear axle is dragged after it at the wheelbase (it cuts
	// the corner as a real one does), the trailer's axles after the hitch. Small steps, so the drag is smooth in a bend.
	const FKind& Kind = Kinds[Car.Kind];
	const double Run = FMath::Max(ToS - FromS, 0.0);
	const int32 N = FMath::Clamp(FMath::CeilToInt32(Run / 0.25), 1, 40);
	FVector2D P, D = Car.Dir;
	double K = 0.0;
	const bool bTrailer = !Kind.Trailer.IsNone();
	const double TrailerReach = FMath::Max(Kind.TrailerRearY - Kind.Kingpin.Y, 1.0);
	for (int32 I = 1; I <= N; ++I)
	{
		const double S = FromS + Run * double(I) / double(N);
		bool bReverse = false;
		double DeckZ = -1e9;
		SampleAhead(Car, S, P, D, K, &bReverse, &DeckZ);
		Car.DeckZ = DeckZ;
		// The kerb offset eases in or out over its distance.
		if (Car.LatLeft > 0.0)
		{
			Car.LatLeft = FMath::Max(0.0, Car.LatLeft - Run / double(N));
			const double F = 1.0 - Car.LatLeft / FMath::Max(Car.LatOver, 0.1);
			const double Smooth = F * F * (3.0 - 2.0 * F);
			Car.Lat = FMath::Lerp(Car.LatFrom, Car.LatTo, Smooth);
		}
		const FVector2D Left(-D.Y, D.X);
		Car.Front = P + Left * Car.Lat;
		const FVector2D Back = Car.Front - Car.Rear;
		const double L = Back.Size();
		if (bReverse) { Car.Rear = Car.Front - D * Kind.Wheelbase; }   // backing in a three-point turn: the body as the lane faces
		else if (L > 1e-6) { Car.Rear = Car.Front - Back / L * Kind.Wheelbase; }
		if (bTrailer)
		{
			const FVector2D Body = (Car.Front - Car.Rear).GetSafeNormal();
			const FVector2D Pin = Car.Rear + Body * (Kind.RearY - Kind.Hitch.Y);
			const FVector2D TB = Pin - Car.TRear;
			const double TL = TB.Size();
			if (TL > 1e-6) { Car.TRear = Pin - TB / TL * TrailerReach; }
		}
	}
	// The front wheels point along the lane at the front axle: their angle to the body is the steering.
	const FVector2D Body = (Car.Front - Car.Rear).GetSafeNormal();
	if (!Body.IsNearlyZero())
	{
		const double Angle = FMath::Atan2(Body.X * D.Y - Body.Y * D.X, FVector2D::DotProduct(Body, D));
		Car.Steer = float(FMath::Clamp(Angle, -Kind.MaxSteer, Kind.MaxSteer));
	}
	PoseBody(Car);
}

void FWbTraffic::PoseBody(FCar& Car) const
{
	const FKind& Kind = Kinds[Car.Kind];
	FVector2D Body = Car.Front - Car.Rear;
	Body = Body.IsNearlyZero() ? Car.Dir : Body.GetSafeNormal();
	Car.Dir = Body;
	// The asset's origin: the rear axle lies RearY behind it (+Y is the rear).
	Car.Pos = Car.Rear + Body * Kind.RearY;
	if (!Kind.Trailer.IsNone())
	{
		const FVector2D Pin = Car.Rear + Body * (Kind.RearY - Kind.Hitch.Y);
		FVector2D T = Pin - Car.TRear;
		T = T.IsNearlyZero() ? Body : T.GetSafeNormal();
		Car.TDir = T;
		Car.TPos = Car.TRear + T * Kind.TrailerRearY;
	}
	else { Car.TPos = Car.Pos; Car.TDir = Car.Dir; }
}

bool FWbTraffic::Place(FCar& Car, bool bAnywhere)
{
	// Somewhere on its town's roads (the busiest more often), out of the camera's sight: nothing appears in view.
	if (!Towns.IsValidIndex(Car.Town) || Towns[Car.Town].Tiles.Num() == 0) { return false; }
	const FTown& Town = Towns[Car.Town];
	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		int32 Pick = Town.Tiles[FMath::Min(int32(Rand01(Car.Rng) * Town.Tiles.Num()), Town.Tiles.Num() - 1)];
		if (BusyMap.Num() > 0)
		{
			for (int32 Try = 0; Try < 3; ++Try)
			{
				const int32 Other = Town.Tiles[FMath::Min(int32(Rand01(Car.Rng) * Town.Tiles.Num()), Town.Tiles.Num() - 1)];
				if (BusyOf(Other) > BusyOf(Pick)) { Pick = Other; }
			}
		}
		const FWbRoadTile& T = Net.Tiles()[Pick];
		if (T.Class == 0 || IsBox(Pick) || T.Degree() < 2) { continue; }   // never start inside a junction, at a dead end or on a road taken up
		if (!bAnywhere && bHaveCam && InView(T.Centre(), 40.0)) { continue; }
		// Not on top of another car.
		bool bTaken = FreshTiles.Contains(Pick);
		for (const int32 J : OnTile[Pick]) { if (Cars.IsValidIndex(J)) { bTaken = true; break; } }
		if (bTaken) { continue; }
		FreshTiles.Add(Pick);
		TArray<int32, TInlineAllocator<4>> Ins;
		for (int32 E = 0; E < 4; ++E) { if (T.Edges & (1 << E)) { Ins.Add(E); } }
		const int32 In = Ins[FMath::Min(int32(Rand01(Car.Rng) * Ins.Num()), Ins.Num() - 1)];
		const int32 Out = ChooseOut(Car, Pick, In);
		Car.State = ECar::Driving;
		Car.Lat = 0.0; Car.LatLeft = 0.0;
		StartAt(Car, Pick, In, Out, Net.WayLength(T, In, Out) * (0.2 + 0.6 * Rand01(Car.Rng)));
		Car.Speed = 0.6 * FMath::Min(Kinds[Car.Kind].MaxSpeed, ClassSpeed(T.Class));
		Car.bLimbo = false;
		return true;
	}
	return false;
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
		if (Next == INDEX_NONE) { continue; }   // never off the map's edge
		const FWbRoadTile& N = Net.Tiles()[Next];
		if (N.Class < T.Class) { W *= 0.3f; }   // from a street into a lane: seldom
		if (N.Degree() == 1) { W *= 0.25f; }    // into a dead end: now and then (it turns in its head)
		if (Town && FVector2D::Distance(N.Centre(), Town->Centre) > Town->Radius * 1.15) { W *= 0.15f; }   // it keeps to its town
		if (BusyMap.Num() > 0) { W *= FMath::Clamp((float(BusyOf(Next)) + 10.0f) / (float(BusyOf(Tile)) + 10.0f), 0.15f, 2.5f); }   // to the busier road
		Weights[E] = W;
		Total += W;
	}
	if (Total <= 0.0f) { return In; }   // a dead end (or the map's edge): it turns round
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

// ---- The camera: what is near and what is in sight ---------------------------------------------------------

void FWbTraffic::UpdateView()
{
	bHaveCam = false;
	if (!Owner || !Owner->GetWorld()) { return; }
	const APlayerController* PC = Owner->GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) { return; }
	CamMap = Wb::ToMap(PC->PlayerCameraManager->GetCameraLocation());
	const FVector F = PC->PlayerCameraManager->GetCameraRotation().Vector();
	CamFwd = FVector(F.X, -F.Y, F.Z).GetSafeNormal();
	const double Fov = FMath::DegreesToRadians(FMath::Clamp(double(PC->PlayerCameraManager->GetFOVAngle()), 5.0, 120.0));
	CamTanHalf = FMath::Tan(Fov * 0.5);
	CamTanHalfV = CamTanHalf * 0.6;   // a wide screen: the vertical half-angle (generous)
	bHaveCam = true;
}

bool FWbTraffic::InView(const FVector2D& P, double Margin) const
{
	if (!bHaveCam) { return true; }   // without a camera, everything counts as seen (nothing jumps)
	const FVector V(P.X - CamMap.X, P.Y - CamMap.Y, 0.0);
	// The point at about ground height (the camera's own height above it is what matters for the angles).
	const FVector Rel(V.X, V.Y, -CamHeight);
	const double Ahead = FVector::DotProduct(Rel, CamFwd);
	if (Ahead <= 0.0) { return false; }
	const FVector Right = FVector::CrossProduct(CamFwd, FVector::UpVector).GetSafeNormal();
	const FVector Up = FVector::CrossProduct(Right, CamFwd);
	const double Slack = Margin;
	return FMath::Abs(FVector::DotProduct(Rel, Right)) <= Ahead * CamTanHalf + Slack && FMath::Abs(FVector::DotProduct(Rel, Up)) <= Ahead * CamTanHalfV + Slack;
}

// ---- Driving --------------------------------------------------------------------------------------------------

double FWbTraffic::RoomBeyond(const FCar& Car, int32 K) const
{
	// How much of the lane beyond the box at Path[K] is free: to the tail of the first vehicle there (a moving one is
	// given the room it will make), less what the vehicles already let into the box toward the same lane will take.
	if (K + 1 >= Car.Path.Num()) { return 1e6; }
	double Room = 1e6, Base = 0.0;
	for (int32 M = K + 1; M < Car.Path.Num() && M <= K + 3 && Room >= 1e6; ++M)
	{
		const FStep& St = Car.Path[M];
		if (const TArray<int32, TInlineAllocator<4>>* Occ = Occupants(St)) for (const int32 J : *Occ)
		{
			const FCar& O = Cars[J];
			if (&O == &Car || O.Path.Num() == 0 || O.Path[0].In != St.In || O.Path[0].Bridge != St.Bridge) { continue; }
			const double Tail = Base + O.S - Kinds[O.Kind].Tail + O.Speed * 1.5;
			Room = FMath::Min(Room, Tail);
		}
		// A company vehicle standing in that lane.
		if (const TArray<int32, TInlineAllocator<2>>* On = ObstaclesOn.Find(St.Tile))
		{
			FVector2D P, D; double Kc = 0.0;
			LanePoint(St, 0.0, P, D, Kc);
			for (const int32 I : *On)
			{
				const FObstacle& Ob = Obstacles[I];
				if (FVector2D::DotProduct(Ob.Dir, D) < 0.5) { continue; }
				Room = FMath::Min(Room, Base + FVector2D::DotProduct(Ob.Pos - P, D) - Ob.Half);
			}
		}
		Base += St.Len;
	}
	const FJunctionBox* Box = Boxes.Find(Car.Path[K].Tile);
	if (Box)
	{
		for (const int32 J : Box->Inside)
		{
			if (!Cars.IsValidIndex(J) || &Cars[J] == &Car) { continue; }
			const FCar& O = Cars[J];
			// heading for the same lane beyond: its whole length is spoken for, less what it is already past the box
			for (const FStep& St : O.Path) { if (St.Tile == Car.Path[K].Tile) { if (St.Out == Car.Path[K].Out) { Room -= Kinds[O.Kind].Tail + Kinds[O.Kind].Nose + 2.0; } break; } }
		}
	}
	return Room;
}

void FWbTraffic::GrantBoxes()
{
	// Each box lets its waiting vehicles in, first come first served: a vehicle goes when no vehicle inside is on a
	// movement crossing its own, the lane beyond has room for all of it, the crossing is open, and no one who came
	// earlier and is held only by the vehicles inside wants a crossing movement (so nobody starves).
	const TArray<FWbRoadTile>& Tiles = Net.Tiles();
	TMap<int32, bool> Closed;
	for (TPair<int32, FJunctionBox>& Pair : Boxes)
	{
		FJunctionBox& Box = Pair.Value;
		const int32 Tile = Pair.Key;
		const FWbRoadTile& T = Tiles[Tile];
		// Inside: those whose tail has left go out of the list.
		for (int32 I = Box.Inside.Num() - 1; I >= 0; --I)
		{
			const int32 J = Box.Inside[I];
			bool bStill = false;
			if (Cars.IsValidIndex(J) && Cars[J].State != ECar::Parked)
			{
				const FCar& C = Cars[J];
				const double Tail = Kinds[C.Kind].Tail + 0.5;
				for (int32 K = 0; K < C.Path.Num() && !bStill; ++K) { bStill = C.Path[K].Tile == Tile; }
				if (!bStill && C.Behind[0].Tile == Tile) { bStill = C.S < Tail; }
				if (!bStill && C.Behind[1].Tile == Tile) { bStill = C.S + C.Behind[0].Len < Tail; }
			}
			if (!bStill)
			{
				if (Cars.IsValidIndex(J) && Cars[J].BoxTile == Tile) { Cars[J].bGranted = false; Cars[J].BoxTile = INDEX_NONE; }
				Box.Inside.RemoveAtSwap(I, EAllowShrinking::No);
			}
		}
		if (Box.Waiting.Num() == 0) { continue; }
		Box.Waiting.Sort([this](const int32 A, const int32 B) { return Cars[A].ArrivedAt != Cars[B].ArrivedAt ? Cars[A].ArrivedAt < Cars[B].ArrivedAt : Cars[A].Uid < Cars[B].Uid; });
		bool bClosed = false;
		if (T.bCrossing) { bool* Known = Closed.Find(Tile); bClosed = Known ? *Known : Closed.Add(Tile, CrossingClosed(Tile)); }
		// The movement each car makes through this box.
		const auto MoveOf = [Tile](const FCar& C, int32& In, int32& Out, int32& At) -> bool
		{
			for (int32 K = 0; K < C.Path.Num(); ++K) { if (C.Path[K].Tile == Tile) { In = C.Path[K].In; Out = C.Path[K].Out; At = K; return true; } }
			for (const FStep& B : C.Behind) { if (B.Tile == Tile) { In = B.In; Out = B.Out; At = -1; return true; } }
			return false;
		};
		TArray<int32, TInlineAllocator<8>> HeldEarlier;   // waiting, held by those inside
		// night5 roads tool: traffic lights hold every way in but the green ones (the core's cycle on the core's tick, as
		// drawn); at a roundabout a vehicle gives way to the ring, and the ways in do not wait for each other otherwise.
		const uint8 JKind = JunctionKindOf(Tile);
		for (int32 W = 0; W < Box.Waiting.Num(); ++W)
		{
			const int32 I = Box.Waiting[W];
			FCar& Car = Cars[I];
			int32 In = 0, Out = 0, At = 0;
			if (!MoveOf(Car, In, Out, At) || At < 0) { Box.Waiting.RemoveAt(W--); Car.BoxTile = INDEX_NONE; continue; }
			if (bClosed) { continue; }
#ifdef WB_HAVE_ROAD_GEOM
			if (JKind == 2 && wb::road_lights_state(T.X, T.Y, uint8(In), LightsTick) != 2) { continue; }
			if (JKind == 3)
			{
				if (!RoundaboutClear(Tile, Car, In, Box.Inside)) { continue; }
				const FKind& RKind = Kinds[Car.Kind];
				if (RoomBeyond(Car, At) < RKind.Nose + RKind.Tail + 2.0) { continue; }
				Car.bGranted = true;
				Box.Inside.Add(I);
				Box.Waiting.RemoveAt(W--);
				continue;
			}
#endif
			bool bConflict = false;
			for (const int32 J : Box.Inside)
			{
				int32 In2 = 0, Out2 = 0, At2 = 0;
				if (!Cars.IsValidIndex(J) || !MoveOf(Cars[J], In2, Out2, At2)) { continue; }
				if (Conflict(T, In, Out, In2, Out2)) { bConflict = true; break; }
			}
			// A company vehicle in the box, not going our way, holds it.
			if (!bConflict)
			{
				if (const TArray<int32, TInlineAllocator<2>>* On = ObstaclesOn.Find(Tile))
				{
					const FVector2D InDir = Inward(In);
					for (const int32 O : *On) { if (FVector2D::DotProduct(Obstacles[O].Dir, InDir) < 0.7) { bConflict = true; break; } }
				}
			}
			for (int32 H = 0; H < HeldEarlier.Num() && !bConflict; ++H)
			{
				int32 In2 = 0, Out2 = 0, At2 = 0;
				if (MoveOf(Cars[HeldEarlier[H]], In2, Out2, At2) && Conflict(T, In, Out, In2, Out2)) { bConflict = true; }
			}
			if (bConflict) { HeldEarlier.Add(I); continue; }
			const FKind& Kind = Kinds[Car.Kind];
			if (RoomBeyond(Car, At) < Kind.Nose + Kind.Tail + 2.0) { continue; }   // no room beyond: it would block the box
			Car.bGranted = true;
			Box.Inside.Add(I);
			Box.Waiting.RemoveAt(W--);
		}
	}
	for (auto It = Boxes.CreateIterator(); It; ++It) { if (It.Value().Waiting.Num() == 0 && It.Value().Inside.Num() == 0) { It.RemoveCurrent(); } }
}

void FWbTraffic::Step(double Dt)
{
	const TArray<FWbRoadTile>& Tiles = Net.Tiles();
	Now += Dt;
	++StepsDone;
	for (TArray<int32, TInlineAllocator<4>>& L : OnTile) { L.Reset(); }
	BridgeOn.Reset();
	FreshTiles.Reset();
	for (int32 I = 0; I < Cars.Num(); ++I)
	{
		const FCar& C = Cars[I];
		if (C.State == ECar::Parked || !C.bActive || C.bLimbo || C.Path.Num() == 0) { continue; }
		const FStep& St = C.Path[0];
		if (St.Bridge != 0) { BridgeOn.FindOrAdd((int64(St.Bridge) << 32) | int64(St.CoreTile)).Add(I); }
		else if (OnTile.IsValidIndex(St.Tile)) { OnTile[St.Tile].Add(I); }
	}
	GrantBoxes();
	const double EraSlow = Year < 1918 ? 0.75 : 1.0;
	constexpr double MinGap = 2.0, Headway = 1.1;
	int32 Waiting = 0;
	for (int32 I = 0; I < Cars.Num(); ++I)
	{
		FCar& Car = Cars[I];
		if (!Car.bActive || Car.Path.Num() == 0) { continue; }
		if (Car.Every > 1 && ((StepsDone + int64(Car.Uid)) % Car.Every) != 0) { continue; }
		const double H = Dt * double(FMath::Clamp<int64>(StepsDone - Car.SteppedAt, 1, Car.Every));
		Car.SteppedAt = StepsDone;
		Car.WasPos = Car.Pos; Car.WasDir = Car.Dir; Car.WasTPos = Car.TPos; Car.WasTDir = Car.TDir;
		Car.WasRolled = Car.Rolled; Car.WasSteer = Car.Steer; Car.WasPitch = Car.Pitch; Car.WasRoll = Car.Roll; Car.WasDeckZ = Car.DeckZ;
		const FKind& Kind = Kinds[Car.Kind];
		if (Car.bLimbo) { Car.Park -= float(H); if (Car.Park > 0.0f) { continue; } Car.Park = 1.0f; if (Place(Car)) { Car.WasPos = Car.Pos; Car.WasDir = Car.Dir; Car.WasTPos = Car.TPos; Car.WasTDir = Car.TDir; } continue; }
		if (Car.State == ECar::Parked)
		{
			// Now and then a parked car pulls out, when nothing is coming up its lane close behind.
			Car.Park -= float(H);
			if (Car.Park > 0.0f) { continue; }
			const FStep& St = Car.Path[0];
			bool bClear = true;
			for (const int32 J : OnTile[St.Tile]) { const FCar& O = Cars[J]; if (O.Path[0].In == St.In && O.S < Car.S + 2.0 && O.S > Car.S - 25.0) { bClear = false; break; } }
			const int32 Prev = Net.Beyond(St.Tile, St.In);
			if (bClear && Prev != INDEX_NONE) { for (const int32 J : OnTile[Prev]) { const FCar& O = Cars[J]; if (O.Path[0].Out == Opposite(St.In) && O.Path[0].Len - O.S < 25.0) { bClear = false; break; } } }
			if (!bClear) { Car.Park = 1.0f; continue; }
			HideParked(Car);
			KerbsTaken.Remove(Car.Kerb);
			Car.Kerb = INDEX_NONE;
			Car.State = ECar::PullingOut;
			Car.Blink = -1;
			Car.LatFrom = Car.Lat; Car.LatTo = 0.0; Car.LatOver = Car.LatLeft = 11.0;
			Car.Park = 60.0f + 240.0f * Rand01(Car.Rng);
			OnTile[St.Tile].Add(I);
			continue;
		}
		// The plan: as far ahead as it could need to brake, and a little more.
		const double Look = FMath::Max(30.0, Car.Speed * Car.Speed / (2.0 * Kind.Brake) + 25.0);
		PlanAhead(Car, Look);
		// What it wants: the road's speed (its own taste a little either side), less in the bends ahead (its grip on the
		// lane's radius), braking for each in good time.
		double Want = FMath::Min(Kind.MaxSpeed, ClassSpeed(Car.Path[0].Cls) * Car.Desire) * EraSlow;
		{
			double D = -Car.S;
			for (int32 K = 0; K < Car.Path.Num() && D < Look; ++K)
			{
				const FStep& St = Car.Path[K];
				const double Cap = FMath::Min(FMath::Sqrt(Kind.Grip * FMath::Max(double(St.Radius), 1.0)), ClassSpeed(St.Cls) * Car.Desire * EraSlow);
				const double Reach = FMath::Max(D, 0.0);
				Want = FMath::Min(Want, FMath::Sqrt(Cap * Cap + 2.0 * Kind.Brake * 0.8 * Reach));
				D += St.Len;
			}
		}
		// What is ahead: the nearest tail in its lane along the plan, a company vehicle, a box's line, its kerb place.
		double Gap = 1e9, LeadSpeed = 0.0;
		const auto Consider = [&Gap, &LeadSpeed](double G, double V) { if (G < Gap) { Gap = G; LeadSpeed = V; } };
		double D = -Car.S;
		int32 BoxAt = INDEX_NONE;
		double BoxLine = 1e9;
		for (int32 K = 0; K < Car.Path.Num() && D < Look; ++K)
		{
			const FStep& St = Car.Path[K];
			if (const TArray<int32, TInlineAllocator<4>>* Occ = Occupants(St)) for (const int32 J : *Occ)
			{
				if (J == I) { continue; }
				const FCar& O = Cars[J];
				if (O.Path[0].In != St.In || O.Path[0].Bridge != St.Bridge || (K == 0 && O.S <= Car.S)) { continue; }
				Consider(D + O.S - Kinds[O.Kind].Tail - Kind.Nose, O.Speed);
			}
			if (const TArray<int32, TInlineAllocator<2>>* On = ObstaclesOn.Find(St.Tile))
			{
				for (const int32 OI : *On)
				{
					const FObstacle& Ob = Obstacles[OI];
					const FVector2D R = Ob.Pos - Car.Front;
					const double Along = FVector2D::DotProduct(R, Car.Dir);
					const double Side = FMath::Abs(Car.Dir.X * R.Y - Car.Dir.Y * R.X);
					const double Same = FVector2D::DotProduct(Ob.Dir, Car.Dir);
					if (Along <= 0.0 || Along > Look) { continue; }
					if (Same > 0.5 && Side < (Ob.Width + Kind.Width) * 0.5 + 0.3) { Consider(Along - Ob.Half - Kind.Nose, 0.0); }
					else if (Same <= 0.5 && Same > -0.5 && Side < Ob.Half + Kind.Width) { Consider(Along - Ob.Width * 0.5 - Kind.Nose - 1.0, 0.0); }   // crossing in front of it
				}
			}
			// Someone on foot in its way (on the lane ahead, within its width and a little).
			if (const TArray<int32, TInlineAllocator<2>>* On = PeopleOn.Find(St.Tile))
			{
				for (const int32 Who : *On)
				{
					const FVector2D R = FVector2D(People[Who].X, People[Who].Y) - Car.Front;
					const double Along = FVector2D::DotProduct(R, Car.Dir);
					const double Side = FMath::Abs(Car.Dir.X * R.Y - Car.Dir.Y * R.X);
					if (Along > 0.0 && Along < FMath::Min(Look, 18.0) && Side < Kind.Width * 0.5 + 0.6) { Consider(Along - Kind.Nose - 1.2, 0.0); }
				}
			}
			if (K >= 1 && BoxAt == INDEX_NONE && St.Bridge == 0 && Tiles.IsValidIndex(St.Tile) && IsBox(St.Tile)) { BoxAt = K; BoxLine = D - Kind.Nose - 0.6; }
			D += St.Len;
		}
		// night5 roads tool: a plan that cannot go on (no way on that the traffic takes, the map's edge) ends in a stop at the
		// end of its last step. It drove straight on past it, off the road and across the fields ("buses drive across a field").
		{
			double End = -Car.S;
			for (const FStep& St : Car.Path) { End += St.Len; }
			FStep Probe;
			if (End < Look && Car.Path.Num() < 8 && !NextStep(Car, Probe))
			{
				if (End < -1.0)
				{
					// already past its road's end (a plan made before this rule): it starts again somewhere out of sight
					if (Car.BoxTile != INDEX_NONE) { if (FJunctionBox* B = Boxes.Find(Car.BoxTile)) { B->Waiting.Remove(I); B->Inside.Remove(I); } Car.BoxTile = INDEX_NONE; Car.bGranted = false; }
					if (Car.Kerb != INDEX_NONE) { KerbsTaken.Remove(Car.Kerb); Car.Kerb = INDEX_NONE; }
					Car.State = ECar::Driving; Car.Blink = 0;
					Car.bLimbo = !Place(Car);
					Car.Park = 1.0f;
					++Stats.Respawned;
					continue;
				}
				Consider(End - 0.3, 0.0);
			}
		}
		const bool bFirstInLane = Gap > BoxLine;
		// The box ahead: it asks to go in when it is near and the first in its lane; until it may, the line is a stop.
		if (BoxAt != INDEX_NONE)
		{
			const int32 BoxTile = Car.Path[BoxAt].Tile;
			if (Car.BoxTile != BoxTile)
			{
				// (still inside the box it was let into: it stays in that box's list until its tail is out)
				if (Car.BoxTile != INDEX_NONE && !Car.bGranted) { if (FJunctionBox* Old = Boxes.Find(Car.BoxTile)) { Old->Waiting.Remove(I); } }
				Car.BoxTile = INDEX_NONE; Car.bGranted = false;
			}
			const double Near = FMath::Max(Car.Speed * Car.Speed / (2.0 * Kind.Brake) + 8.0, 14.0);
			if (Car.BoxTile == INDEX_NONE && bFirstInLane && BoxLine < Near)
			{
				Car.BoxTile = BoxTile;
				Car.bGranted = false;
				Car.ArrivedAt = Now;
				Boxes.FindOrAdd(BoxTile).Waiting.Add(I);
			}
			// A crossing that closes before it is in: it stops, if it still can.
			if (Car.bGranted && Tiles[BoxTile].bCrossing && BoxLine > Car.Speed * Car.Speed / (2.0 * Kind.Brake * 1.5) + 0.5 && CrossingClosed(BoxTile))
			{
				if (FJunctionBox* B = Boxes.Find(BoxTile)) { B->Inside.Remove(I); B->Waiting.AddUnique(I); }
				Car.bGranted = false;
			}
#ifdef WB_HAVE_ROAD_GEOM
			// night5 roads tool: lights that turn amber or red before it is in: it stops at the line, if it still can.
			if (Car.bGranted && JunctionKindOf(BoxTile) == 2 && BoxLine > Car.Speed * Car.Speed / (2.0 * Kind.Brake * 1.3) + 0.5
				&& wb::road_lights_state(Tiles[BoxTile].X, Tiles[BoxTile].Y, Car.Path[BoxAt].In, LightsTick) != 2)
			{
				if (FJunctionBox* B = Boxes.Find(BoxTile)) { B->Inside.Remove(I); B->Waiting.AddUnique(I); }
				Car.bGranted = false;
			}
#endif
			if (!Car.bGranted) { Consider(BoxLine, 0.0); }
		}
		// Parking: the kerb place is a stop.
		if (Car.State == ECar::ParkingIn && Car.Path.Num() > 0)
		{
			double At = -Car.S, Target = 1e9;
			for (int32 K = 0; K < Car.Path.Num(); ++K) { if (Car.Path[K].Tile == Car.Kerb / 4) { Target = At + Car.Path[K].Len * 0.5; break; } At += Car.Path[K].Len; }
			if (Target >= 1e9) { Car.State = ECar::Driving; KerbsTaken.Remove(Car.Kerb); Car.Kerb = INDEX_NONE; Car.Blink = 0; }
			else
			{
				Consider(Target + 0.0 + MinGap, 0.0);   // MinGap is taken off below: it stops on the place itself
				if (Target < 12.0 && Car.LatLeft <= 0.0 && Car.Lat <= 0.01)
				{
					Car.LatFrom = 0.0; Car.LatTo = FWbRoadNet::LaneOffset(Tiles[Car.Kerb / 4]) * 0.55 + Kind.Width * 0.5;
					Car.LatOver = Car.LatLeft = FMath::Max(Target, 2.0);
					Car.Lat = 0.0;
				}
				if (Target < 0.35 && Car.Speed < 0.3)
				{
					// At the kerb.
					Car.S += Target;
					while (Car.Path.Num() > 1 && Car.S > Car.Path[0].Len) { Car.S -= Car.Path[0].Len; Car.Behind[1] = Car.Behind[0]; Car.Behind[0] = Car.Path[0]; Car.Path.RemoveAt(0); }
					Car.Path.SetNum(1);
					Car.Speed = 0.0; Car.Accel = 0.0;
					Car.State = ECar::Parked;
					Car.Blink = 0;
					Car.Park = 40.0f + 260.0f * Rand01(Car.Rng);
					Car.Lat = FWbRoadNet::LaneOffset(Tiles[Car.Path[0].Tile]) * 0.55 + Kind.Width * 0.5;
					Settle(Car, Car.S, Car.S);
					ShowParked(Car, TerrainNow);
					if (Car.BoxTile != INDEX_NONE) { if (FJunctionBox* B = Boxes.Find(Car.BoxTile)) { B->Waiting.Remove(I); B->Inside.Remove(I); } Car.BoxTile = INDEX_NONE; Car.bGranted = false; }
					continue;
				}
			}
		}
		// The driver: free road toward what it wants, and the gap to what is ahead (an intelligent-driver law), with its
		// own pull-away and comfortable braking; the change of acceleration limited so it never snaps.
		const double V = Car.Speed;
		double A = Kind.Accel * (1.0 - FMath::Pow(FMath::Min(V / FMath::Max(Want, 0.3), 2.0), 4.0));
		if (Want < 0.3 && V > 0.0) { A = -Kind.Brake; }
		if (Gap < 1e8)
		{
			const double G = FMath::Max(Gap, 0.05);
			const double Star = MinGap + FMath::Max(0.0, V * Headway + V * (V - LeadSpeed) / (2.0 * FMath::Sqrt(Kind.Accel * Kind.Brake)));
			A -= Kind.Accel * FMath::Square(Star / G);
		}
		A = FMath::Max(A, -7.5);
		const bool bHard = Gap < MinGap + 0.5 || A < -Kind.Brake * 1.6;
		const double Jerk = (A < Car.Accel ? 5.0 : 2.5) * H;
		Car.Accel = bHard ? A : Car.Accel + FMath::Clamp(A - Car.Accel, -Jerk, Jerk);
		double NewV = FMath::Max(V + Car.Accel * H, 0.0);
		// At rest it waits until the gap has opened to 3 m before it pulls away (no creep and stop).
		if (V < 0.05 && Gap < MinGap + 1.0 && LeadSpeed < 0.5) { NewV = 0.0; Car.Accel = FMath::Min(Car.Accel, 0.0); }
		if (NewV <= 0.0) { Car.Accel = FMath::Max(Car.Accel, -0.5); }
		// Never through what is ahead.
		const double MaxRun = FMath::Max(0.0, Gap - 0.3);
		double Run = FMath::Min(0.5 * (V + NewV) * H, MaxRun);
		if (Run <= 0.0) { NewV = 0.0; }
		Car.Speed = NewV;
		Car.bWaiting = NewV < 0.2 && Gap < 1e8 && Gap < MinGap + 2.0;
		Waiting += Car.bWaiting ? 1 : 0;
		// Standing at a box's line too long (a knot of junctions): it takes another way; one out of sight starts afresh.
		Car.Waited = (!Car.bGranted && Car.BoxTile != INDEX_NONE && NewV < 0.1) ? Car.Waited + float(H) : 0.0f;
		Car.Stood = NewV < 0.1 ? Car.Stood + float(H) : 0.0f;
		if (Car.Waited > 25.0f && BoxAt != INDEX_NONE && BoxAt + 1 <= Car.Path.Num())
		{
			const FStep& Bx = Car.Path[BoxAt];
			const FWbRoadTile& BT = Tiles[Bx.Tile];
			int32 Best = INDEX_NONE;
			for (int32 E = 0; E < 4; ++E)
			{
				if (E == Bx.In || E == Bx.Out || !(BT.Edges & (1 << E)) || Net.Beyond(Bx.Tile, E) == INDEX_NONE) { continue; }
				Best = E;
				if (Rand01(Car.Rng) < 0.5f) { break; }
			}
			if (Best != INDEX_NONE)
			{
				if (FJunctionBox* B = Boxes.Find(Bx.Tile)) { B->Waiting.Remove(I); }
				Car.Path.SetNum(BoxAt);
				Car.Path.Add(MakeStep(Bx.Tile, Bx.In, Best, Car.MLane));
				FillStep(Car, BoxAt - 1);
				Car.BoxTile = INDEX_NONE;
				++Stats.Rerouted;
			}
			Car.Waited = 0.0f;
		}
		if (Car.Stood > 60.0f && !InView(Car.Pos, 60.0))
		{
			if (Car.BoxTile != INDEX_NONE) { if (FJunctionBox* B = Boxes.Find(Car.BoxTile)) { B->Waiting.Remove(I); B->Inside.Remove(I); } }
			if (Car.Kerb != INDEX_NONE) { KerbsTaken.Remove(Car.Kerb); Car.Kerb = INDEX_NONE; }
			Car.State = ECar::Driving; Car.Blink = 0;
			Car.bLimbo = !Place(Car);
			Car.Park = 1.0f;
			++Stats.Respawned;
			continue;
		}
		// Driving on: the axles dragged along, then the steps it has finished left behind.
		const double FromS = Car.S;
		Car.S += Run;
		Car.Rolled += Run;
		Settle(Car, FromS, Car.S);
		while (Car.Path.Num() > 1 && Car.S >= Car.Path[0].Len)
		{
			Car.S -= Car.Path[0].Len;
			Car.Behind[1] = Car.Behind[0];
			Car.Behind[0] = Car.Path[0];
			Car.Path.RemoveAt(0);
			// Where the lane's offset changes (a wider road, onto or off a motorway) it keeps its place across and eases over.
			double Jump = double(Car.Behind[0].Lane - Car.Path[0].Lane);
#ifdef WB_HAVE_ROAD_GEOM
			// night5 roads tool: onto or off a slip road's link the core's link draws its own lane from one road's to the
			// other's (it takes no lane offset): nothing to keep across, or the car ran beside the road for 16 m.
			if (Car.Behind[0].Core.move == wb::kMoveLink || Car.Path[0].Core.move == wb::kMoveLink) { Jump = 0.0; }
#endif
			if (Car.State == ECar::Driving && FMath::Abs(Jump) > 0.05)
			{
				Car.Lat += Jump;
				Car.LatFrom = Car.Lat; Car.LatTo = 0.0;
				Car.LatOver = Car.LatLeft = FMath::Clamp(FMath::Abs(Car.Lat) * 8.0, 6.0, 40.0);
			}
		}
		if (Car.State == ECar::PullingOut && Car.LatLeft <= 0.0) { Car.State = ECar::Driving; Car.Blink = 0; Car.Lat = 0.0; }

		// Indicators: for the turn at the next box ahead, from 30 m out.
		if (Car.State == ECar::Driving)
		{
			Car.Blink = 0;
			if (BoxAt != INDEX_NONE && BoxLine < 30.0)
			{
				const FStep& Bx = Car.Path.IsValidIndex(BoxAt) ? Car.Path[BoxAt] : Car.Path[0];
				if (Bx.Out != Opposite(Bx.In)) { const FVector2D A2 = -Inward(Bx.In), B2 = -Inward(Bx.Out); Car.Blink = (A2.X * B2.Y - A2.Y * B2.X) > 0.0 ? 1 : -1; }
			}
			// Looking for a kerb now and then (a street, a free place on its side, not in view's middle of a junction).
			Car.Park -= float(H);
			if (Car.Park <= 0.0f && Car.Path.Num() > 2 && Car.Path[2].Bridge == 0 && Tiles.IsValidIndex(Car.Path[2].Tile))
			{
				Car.Park = 30.0f + 90.0f * Rand01(Car.Rng);
				const FStep& St = Car.Path[2];
				const FWbRoadTile& KT = Tiles[St.Tile];
				const bool bKerb = (KT.Edges == (1 | 4) || KT.Edges == (2 | 8)) && KT.Class >= 2 && !KT.bCrossing && !KT.bDeck && St.Out == Opposite(St.In) && !Kind.bBox;
				const int32 Key = St.Tile * 4 + St.In;
				if (bKerb && !KerbsTaken.Contains(Key)) { KerbsTaken.Add(Key); Car.Kerb = Key; Car.State = ECar::ParkingIn; Car.Blink = 1; }
			}
		}
		// The body's lean: nose down under braking, up pulling away; out of a bend by its lateral pull.
		double K0 = 0.0; FVector2D P0, D0;
		SampleAhead(Car, Car.S, P0, D0, K0);
		const float PitchWant = float(FMath::Clamp(Car.Accel * 0.0065, -0.03, 0.03));
		const float RollWant = float(FMath::Clamp(Car.Speed * Car.Speed * K0 * 0.009, -0.035, 0.035));
		Car.Pitch += (PitchWant - Car.Pitch) * 0.3f;
		Car.Roll += (RollWant - Car.Roll) * 0.3f;
		Car.bBrakeLit = Car.Accel < -0.7 || (Car.Speed < 0.1 && Gap < 8.0);
	}
	Stats.Waiting = Waiting;
}

void FWbTraffic::Update(const wb::Snapshot& Snapshot, const FWbTrainRender& Trains, double GameSeconds, const AWbTerrain* Terrain)
{
	if (!bBuilt || !Owner || Net.Tiles().Num() == 0) { return; }
	const double T0 = FPlatformTime::Seconds();
	// The year the world shows: the game's, or (to try a decade) the tune's decade.year.
	const int32 Forced = FMath::RoundToInt32(FWbTune::Get().F(TEXT("decade.year"), FWbTune::Get().F(TEXT("traffic.year"), 0.0f)));
	Year = Forced > 0 ? Forced : Snapshot.year;
	Stats.Year = Year;
	UpdateView();
	TerrainNow = Terrain;
	// roads-engine: on the core's roads (eight directions) the traffic drives the core's own lanes. The map it asks about is
	// the snapshot's (kept while it is used). Switching anew places every vehicle again.
	MapNow = Snapshot.map;
	LightsTick = Snapshot.tick;   // night5 roads tool: the lights' cycle
	WbTrafficSetLightsTick<FWbRoadSurface>(LightsTick);   // the drawn lights follow the same tick (roads-look's, once it has it)
#ifdef WB_HAVE_ROAD_GEOM
	// night5 roads tool: a step keeps its big curve by index (wb::RoadStep::curve). When the map's curves change (one
	// replaced moves every later one down; one becomes whole or broken), every vehicle's planned steps are measured again,
	// so none is drawn on a curve that is now another road's (cars across a field).
	if (bCoreLanes && MapNow && MapNow.get() != CurvesSeen)
	{
		CurvesSeen = MapNow.get();
		const wb::Map& CM = MapNow->map;
		uint64 Sig = 1469598103934665603ull ^ uint64(CM.road_curves.size());
		for (size_t C = 0; C < CM.road_curves.size(); ++C)
		{
			const wb::TrackCurve& Cv = CM.road_curves[C];
			const bool bOk = C < CM.road_curve_info.size() && CM.road_curve_info[C].ok;
			Sig = (Sig ^ (uint64(uint32(Cv.hx)) << 32 ^ uint64(uint32(Cv.hy)) ^ (uint64(uint32(Cv.radius_mm)) << 7) ^ (bOk ? 0x9E37ull : 0ull))) * 1099511628211ull;
		}
		// (and the road bridges: one taken up keeps its record with no pieces; a vehicle planned over it would drive on air)
		for (size_t B = 0; B < CM.road_bridges.size(); ++B) { Sig = (Sig ^ (uint64(CM.road_bridges[B].pieces) << 3) ^ uint64(B)) * 1099511628211ull; }
		if (Sig != CurvesSig)
		{
			const bool bFirst = CurvesSig == 0;
			CurvesSig = Sig;
			int32 Refilled = 0;
			if (!bFirst)
			{
				const auto BridgeGone = [&CM](const FStep& St) { return St.Bridge != 0 && (St.Core.move == wb::kMoveLink ? St.Bridge > CM.road_links.size() : (St.Bridge > CM.road_bridges.size() || CM.road_bridges[St.Bridge - 1u].pieces == 0)); };
				for (int32 I = 0; I < Cars.Num(); ++I)
				{
					FCar& Car = Cars[I];
					if (Car.Path.Num() == 0 || Car.State == ECar::Parked) { continue; }
					if (BridgeGone(Car.Path[0]))
					{
						// on a bridge that was taken up: it starts again somewhere out of sight
						if (Car.BoxTile != INDEX_NONE) { if (FJunctionBox* B = Boxes.Find(Car.BoxTile)) { B->Waiting.Remove(I); B->Inside.Remove(I); } Car.BoxTile = INDEX_NONE; Car.bGranted = false; }
						if (Car.Kerb != INDEX_NONE) { KerbsTaken.Remove(Car.Kerb); Car.Kerb = INDEX_NONE; }
						Car.State = ECar::Driving; Car.Blink = 0;
						Car.bLimbo = !Place(Car);
						Car.Park = 1.0f;
						continue;
					}
					for (int32 K = 1; K < Car.Path.Num(); ++K) { if (BridgeGone(Car.Path[K])) { Car.Path.SetNum(K); break; } }
					for (int32 K = 0; K < Car.Path.Num(); ++K) { FillStep(Car, K); }
					Car.S = FMath::Min(Car.S, double(Car.Path[0].Len));
					++Refilled;
				}
			}
			UE_LOG(LogWb, Verbose, TEXT("LogWb: traffic: the map's road curves changed (%d): %d vehicles' steps measured again"), int32(CM.road_curves.size()), Refilled);
		}
	}
#endif
#ifdef WB_HAVE_ROAD_GEOM
	// (only with the road surfaces drawn as geometry: the kit's modules draw a two-armed tile as an L, the core as a chord)
	const bool bWantCore = MapNow && Net.IsFromCore() && FWbRoadKit::bModulesOff && FWbTune::Get().F(TEXT("traffic.core_lanes"), 1.0f) > 0.5f;
#else
	const bool bWantCore = false;
#endif
	if (bWantCore != bCoreLanes)
	{
		bCoreLanes = bWantCore;
		for (FCar& Car : Cars) { HideParked(Car); }
		Cars.Reset();
		Boxes.Reset();
		KerbsTaken.Reset();
		PopulatedFor = 0;
		UE_LOG(LogWb, Display, TEXT("LogWb: traffic: drives %s"), bCoreLanes ? TEXT("the core's lanes (eight directions, arcs)") : TEXT("the tile net's ways"));
	}
	// The counts follow the decade and the towns' sizes (to the nearest thousand people).
	// The vehicles follow the decade and the set of towns (a new town, or a new year: all placed again); a town that grew past
	// another thousand people is topped up (or thinned) on its own (roads-engine: placing all 150 towns' vehicles again
	// cost 150 ms a frame every 20 to 60 s on the region).
	uint32 Sig = uint32(Year) * 2654435761u;
	for (const wb::TownStatus& T : Snapshot.towns) { Sig = Sig * 16777619u + T.id; }
	// rail (the decades): how busy each road is (the core's, docs/core/api.md 17.7), again when the map or the year changes,
	// or once an economy month. roads-engine: it walks every tile of the map (60 ms on the region): after the first time it
	// is worked out on a worker from a copy of the snapshot, and swapped in when it is done.
	if (BusyJob && BusyJob->bDone.load())
	{
		BusyMap = MoveTemp(BusyJob->Map);
		BusyW = BusyJob->W;
		BusyJob.Reset();
	}
	if (!BusyJob && (bBusyDirty || Year != BusyYear || int32(Snapshot.economy_month) != BusyMonth || BusyW == 0))
	{
		BusySeen = Snapshot.map.get();
		bBusyDirty = false;
		BusyMonth = int32(Snapshot.economy_month);
		BusyYear = Year;
		MotorShare = FWbRailSim::MotorSharePermille(Year);
		const int32 W = Snapshot.map ? Snapshot.map->map.width() : 0;
		if (BusyW == 0)
		{
			std::vector<wb::u16> PerTile;
			FWbRailSim::RoadTraffic(Snapshot, PerTile);
			BusyMap.SetNumUninitialized(int32(PerTile.size()));
			for (int32 I = 0; I < BusyMap.Num(); ++I) { BusyMap[I] = PerTile[size_t(I)]; }
			BusyW = W;
		}
		else
		{
			TSharedPtr<FBusyJob, ESPMode::ThreadSafe> Job = MakeShared<FBusyJob, ESPMode::ThreadSafe>();
			Job->W = W;
			BusyJob = Job;
			std::shared_ptr<const wb::Snapshot> Copy = std::make_shared<const wb::Snapshot>(Snapshot);
			UE::Tasks::Launch(UE_SOURCE_LOCATION, [Job, Copy]()
			{
				std::vector<wb::u16> PerTile;
				FWbRailSim::RoadTraffic(*Copy, PerTile);
				Job->Map.SetNumUninitialized(int32(PerTile.size()));
				for (int32 I = 0; I < Job->Map.Num(); ++I) { Job->Map[I] = PerTile[size_t(I)]; }
				Job->bDone.store(true);
			});
		}
	}
	if (Sig != PopulatedFor)
	{
		PopulatedFor = Sig;
		Populate(Snapshot);
		TownBucket.SetNum(int32(Snapshot.towns.size()));
		for (int32 T = 0; T < TownBucket.Num(); ++T) { TownBucket[T] = Snapshot.towns[size_t(T)].population / 1000u; }
	}
	else if (TownBucket.Num() == int32(Snapshot.towns.size()))
	{
		for (int32 T = 0; T < TownBucket.Num(); ++T)
		{
			const uint32 Now2 = Snapshot.towns[size_t(T)].population / 1000u;
			if (Now2 != TownBucket[T]) { TownBucket[T] = Now2; RetownOne(T, Snapshot); }
		}
	}
	if (Snapshot.map && (Year != CourtsYear || (Snapshot.map.get() != CourtsSeen && FPlatformTime::Seconds() - CourtsAt > 1.0)))
	{
		CourtsYear = Year;
		CourtsSeen = Snapshot.map.get();
		CourtsAt = FPlatformTime::Seconds();
		BuildCourts(Snapshot.map->map, CourtsKeep ? &CourtsKeep->map : nullptr);
		CourtsKeep = Snapshot.map;
	}
	// Which towns are near the camera (every half second): only their vehicles are stepped and drawn. Far from the
	// camera (beyond 1.5 km) they are stepped every fourth step; high above the land none are (they would be specks).
	SinceView += FMath::Max(GameSeconds - Clock, 0.0);
	{
		static double ViewAt = -1.0;
		const double Wall = FPlatformTime::Seconds();
		if (Wall - ViewAt > 0.5 || ViewAt < 0.0)
		{
			ViewAt = Wall;
			const double Ground = Terrain ? Terrain->HeightAt(CamMap.X, CamMap.Y) : 0.0;
			CamHeight = FMath::Max(CamMap.Z - Ground, 1.0);
			// The point the camera looks at on the ground (or below it, when it looks flat).
			const double Down = FMath::Max(-CamFwd.Z, 0.05);
			const double Reach = FMath::Min(CamHeight / Down, 6000.0);
			const FVector2D Focus(CamMap.X + CamFwd.X * Reach, CamMap.Y + CamFwd.Y * Reach);
			// perf (night 5): the radius follows the view: 1.6 times the distance to where the camera looks, from 1 km up to
			// traffic.active_m (3.5 km). Close in (0.5 to 1.8 km, as it is played) the screen ends well inside that; drawing every
			// vehicle within 3.5 km was 1.6-2.5 ms a frame for ~680 of them on his 2000 game.
			const FWbTune& Tn = FWbTune::Get();
			const double Radius = FMath::Clamp(double(Tn.F(TEXT("traffic.active_k"), 1.6f)) * Reach, double(Tn.F(TEXT("traffic.active_min_m"), 1000.0f)), double(Tn.F(TEXT("traffic.active_m"), 3500.0f)));
			const bool bHigh = CamHeight > FWbTune::Get().F(TEXT("traffic.max_height_m"), 2600.0f);
			int32 Active = 0;
			const FVector2D CamXY(CamMap.X, CamMap.Y);
			// roads-engine (perf-cpu's 90 ms in a fast pan): a parked car shown or hidden writes its instances; at most so
			// many a frame, the rest on the next frames (the view is looked at again at once until all are done).
			int32 Budget = FMath::Max(1, int32(FWbTune::Get().F(TEXT("traffic.view_switches"), 150.0f)));
			for (FCar& Car : Cars)
			{
				// Each vehicle by where it is (through traffic wanders far from its square).
				const double Dist = FMath::Min(FVector2D::Distance(Car.Pos, Focus), FVector2D::Distance(Car.Pos, CamXY));
				const bool bNow = bHaveCam ? (!bHigh && Dist < Radius) : true;
				if (bNow != Car.bActive && Car.State == ECar::Parked && Budget <= 0) { ViewAt = Wall - 1.0; Active += Car.bActive ? 1 : 0; continue; }
				if (bNow != Car.bActive)
				{
					if (Car.State == ECar::Parked) { --Budget; }
					Car.bActive = bNow;
					if (Car.State == ECar::Parked) { if (bNow) { ShowParked(Car, Terrain); } else { HideParked(Car); } }
				}
				Car.Every = Dist > 1500.0 ? 4 : 1;
				Active += bNow ? 1 : 0;
			}
			Stats.Active = Active;
		}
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
	// The company's vehicles as obstacles the town's traffic gives way to (a tractor and its trailer each).
	Obstacles.Reset();
	ObstaclesOn.Reset();
	for (const FFleetCar& F : Fleet)
	{
		if (!F.bVisible) { continue; }
		double Len = 8.0, Width = 2.5;
		if (const int32* KindAt = KindIndex.Find(F.Asset)) { Len = Kinds[*KindAt].Length; Width = Kinds[*KindAt].Width; }
		const auto Add = [this](const FVector& P, const FVector& Fw, double Half, double W)
		{
			FObstacle O;
			O.Pos = FVector2D(P.X, P.Y);
			O.Dir = FVector2D(Fw.X, Fw.Y).GetSafeNormal();
			O.Half = Half; O.Width = W;
			O.Tile = Net.IndexAt(FMath::FloorToInt32(P.X / 8.0), FMath::FloorToInt32(P.Y / 8.0));
			const int32 Index = Obstacles.Add(O);
			// On its tile and the ones its length reaches.
			for (const double Along : { -Half, 0.0, Half })
			{
				const FVector2D Q = O.Pos + O.Dir * Along;
				const int32 T = Net.IndexAt(FMath::FloorToInt32(Q.X / 8.0), FMath::FloorToInt32(Q.Y / 8.0));
				if (T != INDEX_NONE) { ObstaclesOn.FindOrAdd(T).AddUnique(Index); }
			}
		};
		Add(F.Pos, F.Forward, Len * 0.5, Width);
		if (F.bTrailer) { Add(F.TrailerPos, F.TrailerForward, 6.5, Width); }
	}
	// People and animals on foot near the camera: whoever stands or walks on a lane is an obstacle (a car waits).
	PeopleOn.Reset();
	People.Reset();
	if (bHaveCam && Owner && FWbTune::Get().F(TEXT("traffic.people"), 1.0f) > 0.5f)
	{
		if (const AWbLife* Life = AWbLife::Get(Owner))
		{
			const double Down = FMath::Max(-CamFwd.Z, 0.05);
			const FVector2D Focus(CamMap.X + CamFwd.X * FMath::Min(CamHeight / Down, 3000.0), CamMap.Y + CamFwd.Y * FMath::Min(CamHeight / Down, 3000.0));
			Life->GetWalkers(Focus, 1200.0, People);
			for (int32 I = 0; I < People.Num(); ++I)
			{
				const int32 T = Net.IndexAt(FMath::FloorToInt32(People[I].X / 8.0), FMath::FloorToInt32(People[I].Y / 8.0));
				if (T != INDEX_NONE) { PeopleOn.FindOrAdd(T).Add(I); }
			}
		}
	}
	// Fixed steps on the game's clock; after a jump (a film's cut, a load) only the last stretch is lived through.
	const double Before = Clock;
	Clock = GameSeconds;
	const int64 Target = FMath::FloorToInt64(Clock / StepSeconds);
	int64 Due = Target - StepIndex;
	if (Due > 50 || Clock < Before) { StepIndex = Target - FMath::Min<int64>(Due, 50); Due = FMath::Min<int64>(Due, 50); }
	if (Due < 0) { StepIndex = Target; Due = 0; }
	for (int64 I = 0; I < Due; ++I) { Step(StepSeconds); }
	StepIndex = Target;
	const double T1 = FPlatformTime::Seconds();
	Draw(FMath::Clamp(Clock / StepSeconds - double(Target), 0.0, 1.0), Terrain);
	Stats.StepMs = (T1 - T0) * 1000.0;
	Stats.DrawMs = (FPlatformTime::Seconds() - T1) * 1000.0;
	int32 Parked = 0, Moving = 0;
	for (const FCar& Car : Cars) { Parked += Car.State == ECar::Parked ? 1 : 0; Moving += (Car.State != ECar::Parked && Car.bActive) ? 1 : 0; }
	Stats.Parked = Parked + CourtCars.Num();
	Stats.Moving = Moving;
	Diagnose();
}

// night5-roads-tool: what stands or drives where the map has no road (traffic.diag 1: logged every 3 s near the camera).
void FWbTraffic::Diagnose()
{
	static double DiagAt = -1.0;
	const double Wall = FPlatformTime::Seconds();
	if (FWbTune::Get().F(TEXT("traffic.diag"), 0.0f) < 0.5f || !MapNow || Wall - DiagAt < 3.0) { return; }
	DiagAt = Wall;
	const wb::Map& M = MapNow->map;
	const double Down = FMath::Max(-CamFwd.Z, 0.05);
	const double Reach = FMath::Min(CamHeight / Down, 6000.0);
	const FVector2D Focus(CamMap.X + CamFwd.X * Reach, CamMap.Y + CamFwd.Y * Reach);
	const auto RoadNear = [&M](const FVector2D& P, int32 R) -> int32
	{
		const int32 TX = FMath::FloorToInt32(P.X / 8.0), TY = FMath::FloorToInt32(P.Y / 8.0);
		int32 Best = 99;
		for (int32 OY = -R; OY <= R; ++OY) { for (int32 OX = -R; OX <= R; ++OX)
		{
			if (!M.has_tile(TX + OX, TY + OY)) { continue; }
			if (wb::road_class(M.tile(TX + OX, TY + OY).road) != wb::kRoadNone) { Best = FMath::Min(Best, FMath::Max(FMath::Abs(OX), FMath::Abs(OY))); }
		} }
		return Best;
	};
	int32 Seen = 0, Off = 0, Logged = 0, StaleNet = 0;
	for (int32 I = 0; I < Cars.Num(); ++I)
	{
		const FCar& Car = Cars[I];
		if (!Car.bActive || Car.State == ECar::Parked || Car.Path.Num() == 0) { continue; }
		if (FVector2D::Distance(Car.Pos, Focus) > 1500.0) { continue; }
		++Seen;
		const int32 Near = RoadNear(Car.Pos, 1);
		FVector2D LP, LD; double LK = 0.0;
		LanePoint(Car.Path[0], Car.S, LP, LD, LK);
		const double OffLane = FVector2D::Distance(LP, Car.Front);
		const FStep& St = Car.Path[0];
		const FWbRoadTile* NT = Net.Tiles().IsValidIndex(St.Tile) ? &Net.Tiles()[St.Tile] : nullptr;
		const wb::u16 MapRoad = NT && M.has_tile(NT->X, NT->Y) ? M.tile(NT->X, NT->Y).road : 0;
		const bool bStale = NT && (wb::road_edges(MapRoad) != NT->Edges || wb::road_class(MapRoad) != NT->Class);
		StaleNet += bStale ? 1 : 0;
		if (Near <= 1 && OffLane < 3.0 && !bStale) { continue; }
		++Off;
		if (Logged++ >= 10) { continue; }
#ifdef WB_HAVE_ROAD_GEOM
		const int32 CurveOf = int32(St.Core.curve);
#else
		const int32 CurveOf = 0;
#endif
		UE_LOG(LogWb, Display, TEXT("LogWb: traffic diag: car %u kind %s town %d%s at (%.1f, %.1f) front (%.1f, %.1f) lane pt (%.1f, %.1f) off %.1f m; road within %d tiles; step net tile %d (%d, %d) edges %d cls %d | map road 0x%x; in %d out %d S %.1f/%.1f lane %.2f curve %d bridge %d coretile %u (%d, %d) limbo %d speed %.1f path %d"),
			Car.Uid, Kinds.IsValidIndex(Car.Kind) ? *Kinds[Car.Kind].Asset.ToString() : TEXT("?"), Car.Town, Towns.IsValidIndex(Car.Town) && Towns[Car.Town].bCountry ? TEXT(" (country)") : TEXT(""),
			Car.Pos.X, Car.Pos.Y, Car.Front.X, Car.Front.Y, LP.X, LP.Y, OffLane, Near, St.Tile, NT ? NT->X : -1, NT ? NT->Y : -1, NT ? NT->Edges : -1, NT ? NT->Class : -1, uint32(MapRoad),
			St.In, St.Out, Car.S, St.Len, St.Lane,
			CurveOf, int32(St.Bridge), St.CoreTile, int32(M.tile_x(St.CoreTile)), int32(M.tile_y(St.CoreTile)),
			Car.bLimbo ? 1 : 0, Car.Speed, Car.Path.Num());
	}
	// Where the lights and roundabouts are (once a map, nearest the camera first): for proof shots.
	static int32 KindsFor = -1;
	if (KindsFor != Net.Tiles().Num())
	{
		KindsFor = Net.Tiles().Num();
		TArray<TPair<double, FIntPoint>> Found[2];
		for (int32 I = 0; I < Net.Tiles().Num(); ++I)
		{
			const FWbRoadTile& T = Net.Tiles()[I];
			if (T.Degree() < 3 || T.Class == 0) { continue; }
			const uint8 K = JunctionKindOf(I);
			if (K == 2 || K == 3) { Found[K - 2].Add(TPair<double, FIntPoint>(FVector2D::Distance(T.Centre(), Focus), FIntPoint(T.X, T.Y))); }
		}
		for (int32 K = 0; K < 2; ++K)
		{
			Found[K].Sort([](const TPair<double, FIntPoint>& A, const TPair<double, FIntPoint>& B) { return A.Key < B.Key; });
			FString List;
			for (int32 J = 0; J < FMath::Min(12, Found[K].Num()); ++J) { List += FString::Printf(TEXT(" (%d, %d)@%.0f,%.0f"), Found[K][J].Value.X, Found[K][J].Value.Y, Found[K][J].Value.X * 8.0 + 4.0, Found[K][J].Value.Y * 8.0 + 4.0); }
			UE_LOG(LogWb, Display, TEXT("LogWb: traffic diag: %d %s, nearest:%s"), Found[K].Num(), K == 0 ? TEXT("junctions with lights") : TEXT("roundabouts"), *List);
		}
	}
	int32 FSeen = 0, FOff = 0;
	for (const FFleetCar& F : Fleet)
	{
		if (!F.bVisible || FVector2D::Distance(FVector2D(F.Pos.X, F.Pos.Y), Focus) > 1500.0) { continue; }
		++FSeen;
		const int32 Near = RoadNear(FVector2D(F.Pos.X, F.Pos.Y), 1);
		if (Near <= 1) { continue; }
		++FOff;
		UE_LOG(LogWb, Display, TEXT("LogWb: traffic diag: company vehicle %u %s at (%.1f, %.1f): no road within a tile; middle (%d, %d) %d->%d along %.2f valid %d state %d"),
			F.Id, *F.Asset.ToString(), F.Pos.X, F.Pos.Y, F.Middle.X, F.Middle.Y, F.Middle.Entry, F.Middle.Exit, F.Middle.Along, F.Middle.bValid ? 1 : 0, int32(F.State));
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: traffic diag: focus (%.0f, %.0f) cam height %.0f: %d moving near, %d off the road or lane (%d on a stale net tile); company %d near, %d off"),
		Focus.X, Focus.Y, CamHeight, Seen, Off, StaleNet, FSeen, FOff);
}

// ---- The towns' vehicles: how many, and where they start ---------------------------------------------------

void FWbTraffic::TownCounts(int32 TownIndex, const wb::Snapshot& Snapshot, int32& OutMoving, int32& OutParked) const
{
	// As Populate counts them (keep the two the same).
	const double Moving = Year < 1918 ? 0.8 : Year < 1950 ? 6.0 : Year < 1990 ? 14.0 : 18.0;
	const double Parked = Year < 1918 ? 0.4 : Year < 1950 ? 5.0 : Year < 1990 ? 20.0 : 26.0;
	const double Scale = FWbTune::Get().F(TEXT("traffic.scale"), 1.0f);
	const FTown& Town = Towns[TownIndex];
	const int32 Population = int32(Snapshot.towns[size_t(TownIndex)].population);
	OutMoving = FMath::Min(FMath::RoundToInt32(Population * Moving * Scale / 1000.0), FMath::Min(300, Town.Tiles.Num() / 2));
	if (BusyMap.Num() > 0)
	{
		const double Dwell = FWbTune::Get().F(TEXT("traffic.dwell_s"), 2.0f);
		double PerHour = 0.0;
		for (const int32 I : Town.Tiles) { PerHour += BusyOf(I); }
		OutMoving = FMath::Min(FMath::RoundToInt32(PerHour * MotorShare / 1000.0 * Dwell / 3600.0 * Scale), FMath::Min(300, Town.Tiles.Num() / 2));
	}
	OutParked = FMath::Min(FMath::RoundToInt32(Population * Parked * Scale / 1000.0), FMath::Min(500, Town.Kerbs.Num()));
}

void FWbTraffic::RemoveCars(const TArray<int32>& Sorted)
{
	if (Sorted.Num() == 0) { return; }
	// New indices for those that stay; the boxes' lists follow.
	TArray<int32> NewIndex;
	NewIndex.SetNumUninitialized(Cars.Num());
	int32 Next = 0, R = 0;
	for (int32 I = 0; I < Cars.Num(); ++I)
	{
		if (R < Sorted.Num() && Sorted[R] == I) { NewIndex[I] = INDEX_NONE; ++R; continue; }
		NewIndex[I] = Next++;
	}
	for (TPair<int32, FJunctionBox>& Pair : Boxes)
	{
		for (int32 K = Pair.Value.Waiting.Num() - 1; K >= 0; --K) { const int32 N = NewIndex.IsValidIndex(Pair.Value.Waiting[K]) ? NewIndex[Pair.Value.Waiting[K]] : INDEX_NONE; if (N == INDEX_NONE) { Pair.Value.Waiting.RemoveAt(K); } else { Pair.Value.Waiting[K] = N; } }
		for (int32 K = Pair.Value.Inside.Num() - 1; K >= 0; --K) { const int32 N = NewIndex.IsValidIndex(Pair.Value.Inside[K]) ? NewIndex[Pair.Value.Inside[K]] : INDEX_NONE; if (N == INDEX_NONE) { Pair.Value.Inside.RemoveAt(K); } else { Pair.Value.Inside[K] = N; } }
	}
	for (int32 K = Sorted.Num() - 1; K >= 0; --K)
	{
		FCar& Car = Cars[Sorted[K]];
		if (Car.Kerb != INDEX_NONE && !Car.bCourt) { KerbsTaken.Remove(Car.Kerb); }
		HideParked(Car);
		Cars.RemoveAt(Sorted[K], EAllowShrinking::No);
	}
}

void FWbTraffic::RetownOne(int32 TownIndex, const wb::Snapshot& Snapshot)
{
	if (!Towns.IsValidIndex(TownIndex) || TownIndex >= RealTowns) { return; }
	int32 WantMoving = 0, WantParked = 0;
	TownCounts(TownIndex, Snapshot, WantMoving, WantParked);
	int32 HaveMoving = 0, HaveParked = 0;
	TArray<int32> Drop;
	for (int32 I = 0; I < Cars.Num(); ++I)
	{
		const FCar& C = Cars[I];
		if (C.Town != TownIndex) { continue; }
		const bool bP = C.State == ECar::Parked;
		const int32 Have = bP ? ++HaveParked : ++HaveMoving;
		// Too many now: those beyond the count go, but only out of sight.
		if (Have > (bP ? WantParked : WantMoving) && !InView(C.Pos, 40.0)) { Drop.Add(I); }
	}
	RemoveCars(Drop);
	// Too few: new ones out of sight (Place keeps them out of view), parked ones at free kerbs.
	TArray<int32> Choice;
	TArray<float> Weights;
	float Total = 0.0f;
	for (int32 K = 0; K < Kinds.Num(); ++K) { if (Year >= Kinds[K].From && Year <= Kinds[K].To) { Choice.Add(K); Weights.Add(Kinds[K].Weight); Total += Kinds[K].Weight; } }
	if (Choice.Num() == 0) { return; }
	const FTown& Town = Towns[TownIndex];
	for (int32 N = 0; N < (WantMoving - HaveMoving) + (WantParked - HaveParked); ++N)
	{
		const bool bParkedNew = N >= WantMoving - HaveMoving;
		FCar Car;
		Car.Town = TownIndex;
		Car.Uid = NextUid++;
		Car.Rng = (Car.Uid * 2654435761u) ^ 0x9E3779B9u;
		if (Car.Rng == 0) { Car.Rng = 1; }
		Car.Paint = uint8(Rand01(Car.Rng) * 255.0f);
		Car.Desire = 0.88f + 0.22f * Rand01(Car.Rng);
		Car.MLane = uint8(Car.Desire > 1.06f ? 2 : Car.Desire > 0.98f ? 1 : 0);
		Car.Park = 20.0f + 100.0f * Rand01(Car.Rng);
		float Pick = Rand01(Car.Rng) * Total;
		Car.Kind = Choice.Last();
		for (int32 C = 0; C < Choice.Num(); ++C) { Pick -= Weights[C]; if (Pick <= 0.0f) { Car.Kind = Choice[C]; break; } }
		if (bParkedNew)
		{
			if (Town.Kerbs.Num() == 0) { break; }
			bool bOk = false;
			for (int32 Try = 0; Try < 6 && !bOk; ++Try)
			{
				const int32 I = Town.Kerbs[FMath::Min(int32(Rand01(Car.Rng) * Town.Kerbs.Num()), Town.Kerbs.Num() - 1)];
				const FWbRoadTile& T = Net.Tiles()[I];
				if (T.Degree() != 2 || T.Class < 2 || InView(T.Centre(), 40.0)) { continue; }
				const int32 In = Rand01(Car.Rng) < 0.5f ? ((T.Edges & 1) ? 0 : 1) : ((T.Edges & 1) ? 2 : 3);
				if (KerbsTaken.Contains(I * 4 + In)) { continue; }
				KerbsTaken.Add(I * 4 + In);
				Car.Kerb = I * 4 + In;
				Car.State = ECar::Parked;
				Car.Lat = FWbRoadNet::LaneOffset(T) * 0.55 + Kinds[Car.Kind].Width * 0.5;
				StartAt(Car, I, In, Opposite(In), Net.WayLength(T, In, Opposite(In)) * (0.3 + 0.4 * Rand01(Car.Rng)));
				Car.Park = 30.0f + 300.0f * Rand01(Car.Rng);
				bOk = true;
			}
			if (!bOk) { continue; }
		}
		else if (!Place(Car)) { continue; }
		Car.bActive = false;   // the next look at the view shows it (and draws a parked one)
		Cars.Add(MoveTemp(Car));
	}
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
	const bool bSameTowns = RealTowns == int32(Snapshot.towns.size()) && Cars.Num() > 0;
	for (FCar& Car : Cars)
	{
		if (bSameTowns && Kinds.IsValidIndex(Car.Kind) && Year >= Kinds[Car.Kind].From && Year <= Kinds[Car.Kind].To) { Kept.Add(MoveTemp(Car)); }
		else { HideParked(Car); }
	}
	Towns.Reset();
	Cars.Reset();
	Boxes.Reset();
	KerbsTaken.Reset();
	FreshTiles.Reset();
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
	if (Choice.Num() == 0) { for (FCar& Car : Kept) { HideParked(Car); } return; }
	for (const wb::TownStatus& S : Snapshot.towns)
	{
		FTown Town;
		Town.Centre = FVector2D(S.cx * 8.0 + 4.0, S.cy * 8.0 + 4.0);
		Town.Radius = 512.0;   // the core's reach of a town (kTownReachTiles)
		Towns.Add(MoveTemp(Town));
	}
	AssignTownTiles(Towns.Num());
	const double Dwell = FWbTune::Get().F(TEXT("traffic.dwell_s"), 2.0f);
	const double CountryShare = FWbTune::Get().F(TEXT("traffic.country"), 1.0f);
	for (int32 TownIndex = 0; TownIndex < Towns.Num(); ++TownIndex)
	{
		FTown& Town = Towns[TownIndex];
		const bool bReal = TownIndex < RealTowns;
		const int32 Population = bReal ? int32(Snapshot.towns[size_t(TownIndex)].population) : 0;
		const uint32 SeedId = bReal ? uint32(Snapshot.towns[size_t(TownIndex)].id) : 0x51ED0000u + uint32(TownIndex);
		Town.Moving = bReal ? FMath::Min(FMath::RoundToInt32(Population * Moving * Scale / 1000.0), FMath::Min(300, Town.Tiles.Num() / 2)) : 0;
		if (BusyMap.Num() > 0)
		{
			// rail (the decades): as busy as the core says its roads are (wb::present::road_traffic, docs/core/api.md 17.7);
			// roads-engine: the country's roads too (through traffic), a car every few hundred metres on a busy main road.
			double PerHour = 0.0;
			for (const int32 I : Town.Tiles) { PerHour += BusyOf(I); }
			const int32 Cap = bReal ? FMath::Min(300, Town.Tiles.Num() / 2) : FMath::Min(40, Town.Tiles.Num() / 6);
			Town.Moving = FMath::Min(FMath::RoundToInt32(PerHour * MotorShare / 1000.0 * Dwell / 3600.0 * Scale * (bReal ? 1.0 : CountryShare)), Cap);
		}
		else if (!bReal)
		{
			Town.Moving = FMath::Min(FMath::RoundToInt32(Town.Tiles.Num() * (Year < 1918 ? 0.002 : Year < 1950 ? 0.01 : 0.025) * Scale * CountryShare), 40);
		}
		Town.Parked = bReal ? FMath::Min(FMath::RoundToInt32(Population * Parked * Scale / 1000.0), FMath::Min(500, Town.Kerbs.Num())) : 0;
		const FTown& Made = Town;
		int32 HaveMoving = 0, HaveParked = 0;
		for (FCar& Car : Kept)
		{
			if (Car.Town != TownIndex || Car.Uid == 0) { continue; }
			const bool bParkedCar = Car.State == ECar::Parked;
			if (bParkedCar ? HaveParked >= Made.Parked : HaveMoving >= Made.Moving) { HideParked(Car); Car.Uid = 0; continue; }
			(bParkedCar ? HaveParked : HaveMoving)++;
			if (Car.Kerb != INDEX_NONE) { KerbsTaken.Add(Car.Kerb); }
			Car.bGranted = false; Car.BoxTile = INDEX_NONE;
			Cars.Add(MoveTemp(Car));
			Car.Uid = 0;
		}
		KeptCount += HaveMoving + HaveParked;
		for (int32 N = 0; N < Made.Moving + Made.Parked; ++N)
		{
			const bool bParkedSlot = N >= Made.Moving;
			if (bParkedSlot ? N - Made.Moving < HaveParked : N < HaveMoving) { continue; }   // one of those kept
			FCar Car;
			Car.Town = TownIndex;
			Car.Uid = NextUid++;
			Car.Rng = (SeedId * 2654435761u) ^ (uint32(N) * 2246822519u) ^ 0x9E3779B9u ^ (Kept.Num() > 0 ? PopulatedFor * 0x85EBCA6Bu : 0u);
			if (Car.Rng == 0) { Car.Rng = 1; }
			Car.Paint = uint8(Rand01(Car.Rng) * 255.0f);
			Car.Desire = 0.88f + 0.22f * Rand01(Car.Rng);
			Car.MLane = uint8(Car.Desire > 1.06f ? 2 : Car.Desire > 0.98f ? 1 : 0);   // on a motorway: the quicker further in
			Car.Park = 20.0f + 100.0f * Rand01(Car.Rng);
			float Pick = Rand01(Car.Rng) * TotalWeight;
			Car.Kind = Choice.Last();
			for (int32 C = 0; C < Choice.Num(); ++C) { Pick -= ChoiceWeight[C]; if (Pick <= 0.0f) { Car.Kind = Choice[C]; break; } }
			if (bParkedSlot)
			{
				// One to a side of a street's tile, facing the way the traffic keeps on that side.
				if (Made.Kerbs.Num() == 0) { continue; }
				bool bOk = false;
				for (int32 Try = 0; Try < 6 && !bOk; ++Try)
				{
					const int32 I = Made.Kerbs[FMath::Min(int32(Rand01(Car.Rng) * Made.Kerbs.Num()), Made.Kerbs.Num() - 1)];
					const FWbRoadTile& T = Tiles[I];
					if (T.Degree() != 2 || T.Class < 2) { continue; }
					const int32 In = Rand01(Car.Rng) < 0.5f ? ((T.Edges & 1) ? 0 : 1) : ((T.Edges & 1) ? 2 : 3);
					if (KerbsTaken.Contains(I * 4 + In)) { continue; }
					KerbsTaken.Add(I * 4 + In);
					Car.Kerb = I * 4 + In;
					Car.State = ECar::Parked;
					Car.Lat = FWbRoadNet::LaneOffset(T) * 0.55 + Kinds[Car.Kind].Width * 0.5;
					StartAt(Car, I, In, Opposite(In), Net.WayLength(T, In, Opposite(In)) * (0.3 + 0.4 * Rand01(Car.Rng)));
					Car.Park = 30.0f + 300.0f * Rand01(Car.Rng);
					bOk = true;
				}
				if (!bOk) { continue; }
			}
			else if (!Place(Car, /*bAnywhere*/ true)) { continue; }
			Cars.Add(MoveTemp(Car));
		}
	}
	// The kept ones that found no place in the new counts.
	for (FCar& Car : Kept) { if (Car.Uid != 0) { HideParked(Car); } }
	// Everything shows again in its town's own time (the next view check).
	for (FCar& Car : Cars) { if (Car.State == ECar::Parked && Car.Slots.Num() == 0) { Car.bActive = false; } }
	Stats.Towns = Towns.Num();
	int32 Parked2 = 0;
	for (const FCar& Car : Cars) { Parked2 += Car.State == ECar::Parked ? 1 : 0; }
	UE_LOG(LogWb, Display, TEXT("LogWb: traffic: %d: %d vehicles in %d towns (%d moving, %d parked) of %d kinds of the years, %d of them kept from before"), Year, Cars.Num(), Towns.Num(), Cars.Num() - Parked2, Parked2, Choice.Num(), KeptCount);
}

void FWbTraffic::BuildCourts(const wb::Map& Map, const wb::Map* Older)
{
	// rail (the decades): the towns' parking courts (the core's yards, kYardParking: docs/core/api.md 17.5) with cars parked
	// nose-in, three bays of 2.5 m to a tile along the edge it is driven into from. Each bay picks its car from its own place,
	// so building the courts again (a new street, a new year) keeps the cars that stay: roads-engine: only the bays that
	// changed are written (the parked batches are written per instance).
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
	TMap<int32, int32> Was;   // bay key -> index in the old list
	for (int32 I = 0; I < CourtCars.Num(); ++I) { Was.Add(CourtCars[I].Kerb, I); }
	TArray<FCar> Made;
	const auto IsCourt = [&Map](int32 X, int32 Y)
	{
		if (!Map.has_tile(X, Y)) { return false; }
		const wb::Tile& T = Map.tile(X, Y);
		return T.yard == wb::kYardParking && wb::road_class(T.road) == 0 && T.track == 0 && (T.flags & wb::kTileBlocked) == 0 && T.station == 0 && T.depot == 0;
	};
	const auto IsRoad = [&Map](int32 X, int32 Y) { return Map.has_tile(X, Y) && wb::road_class(Map.tile(X, Y).road) != 0; };
	int32 Tiles = 0;
	// Only the map's chunks that changed since the last scan (the towns change a few a second), unless the year or the
	// map's size changed: then all of it. The cars of the chunks not looked at stay as they are.
	const bool bPart = Older && Older->width() == Map.width() && Older->height() == Map.height() && CourtsYearDone == Year;
	TSet<FIntPoint> Look;
	if (bPart)
	{
		for (int32 CY = 0; CY < Map.chunks_y(); ++CY) { for (int32 CX = 0; CX < Map.chunks_x(); ++CX) { if (!FWbRailSim::ChunkUnchanged(Map, *Older, CX, CY)) { Look.Add(FIntPoint(CX, CY)); } } }
		if (Look.Num() == 0) { return; }
		// Those chunks' cars are looked at again (kept when their bay picks the same car), the others carried over.
		for (int32 I = 0; I < CourtCars.Num(); ++I)
		{
			const int32 T = CourtCars[I].Kerb / 4;
			const FIntPoint C((T % 4096) / wb::kMapChunk, (T / 4096) / wb::kMapChunk);
			if (!Look.Contains(C)) { Made.Add(MoveTemp(CourtCars[I])); CourtCars[I].Kerb = INDEX_NONE; CourtCars[I].Slots.Reset(); }
		}
	}
	CourtsYearDone = Year;
	const auto ScanTile = [&](int32 X, int32 Y)
	{
		if (!IsCourt(X, Y)) { return; }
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
					const int32 Key = ((Y * 4096 + X) * 4) + (B + 1);
					const uint8 Paint = uint8(Rand01(Rng) * 255.0f);
					if (const int32* Old = Was.Find(Key); Old && CourtCars[*Old].Kind == Kind && CourtCars[*Old].Paint == Paint)
					{
						Made.Add(MoveTemp(CourtCars[*Old]));
						CourtCars[*Old].Kerb = INDEX_NONE;   // taken over
						continue;
					}
					FCar Car;
					Car.Kind = Kind;
					Car.State = ECar::Parked;
					Car.bCourt = true;
					Car.Rng = Rng;
					Car.Uid = NextUid++;
					Car.Paint = Paint;
					Car.Kerb = Key;
					// Nose in: its back a little in from the edge, not quite square and not quite in the middle of its bay.
					const double Back = 3.55 - 0.25 * Rand01(Rng);
					const double Turn = FMath::DegreesToRadians((Rand01(Rng) - 0.5f) * 7.0f);
					Car.Dir = (-Out).GetRotated(FMath::RadiansToDegrees(Turn)).GetSafeNormal();
					Car.Pos = Centre + Out * (Back - Kinds[Kind].Length * 0.5) + Along * (B * 2.5 + (Rand01(Rng) - 0.5f) * 0.3);
					Car.WasPos = Car.Pos; Car.WasDir = Car.Dir; Car.TPos = Car.WasTPos = Car.Pos; Car.TDir = Car.WasTDir = Car.Dir;
					Made.Add(MoveTemp(Car));
				}
	};
	if (CarKinds.Num() > 0 && Taken > 0.0)
	{
		if (bPart)
		{
			for (const FIntPoint& C : Look)
			{
				for (int32 Y = C.Y * wb::kMapChunk; Y < FMath::Min((C.Y + 1) * wb::kMapChunk, Map.height()); ++Y)
				{
					for (int32 X = C.X * wb::kMapChunk; X < FMath::Min((C.X + 1) * wb::kMapChunk, Map.width()); ++X) { ScanTile(X, Y); }
				}
			}
		}
		else
		{
			for (int32 Y = 0; Y < Map.height() && Made.Num() < 8000; ++Y) { for (int32 X = 0; X < Map.width(); ++X) { ScanTile(X, Y); } }
		}
	}
	int32 Gone = 0, New = 0;
	for (FCar& Old : CourtCars) { if (Old.Kerb != INDEX_NONE) { HideParked(Old); ++Gone; } }
	CourtCars = MoveTemp(Made);
	for (FCar& Car : CourtCars) { if (Car.Slots.Num() == 0) { ShowParked(Car, TerrainNow); ++New; } }
	if (Year != CourtsLogged || New + Gone > 50)
	{
		CourtsLogged = Year;
		UE_LOG(LogWb, Display, TEXT("LogWb: traffic: %d: %d cars parked on %d tiles of parking courts (%.0f %% of the bays; %d new, %d gone)"), Year, CourtCars.Num(), Tiles, Taken * 100.0, New, Gone);
	}
}

// ---- Drawing --------------------------------------------------------------------------------------------------

namespace
{
	const FTransform& HiddenXf()
	{
		static const FTransform X(FQuat::Identity, FVector(0.0, 0.0, -1.0e7), FVector(1.0e-4));
		return X;
	}
}

int32 FWbTraffic::ArtBatch(FName Mesh, FName PaintSlot, FName PaintSlot2, uint32 PaintKey, const FLinearColor& Colour, const FLinearColor& Colour2, bool bStatic)
{
	const bool bPainted = !PaintSlot.IsNone() || !PaintSlot2.IsNone();
	// Found by a number made of the mesh's name, the paint and whether it is the parked kind (called for every part of
	// every vehicle every frame: no strings).
	const uint64 Fast = (uint64(GetTypeHash(Mesh)) << 32) ^ (uint64(bPainted ? PaintKey + 1u : 0u) << 1) ^ (bStatic ? 1ull : 0ull);
	if (const int32* Found = BatchFast.Find(Fast)) { return *Found; }
	const FString Key = (bStatic ? TEXT("parked|") : TEXT("")) + (bPainted ? FString::Printf(TEXT("%s#%u"), *Mesh.ToString(), PaintKey) : Mesh.ToString());
	if (const int32* Found = BatchIndex.Find(Key)) { BatchFast.Add(Fast, *Found); return *Found; }
	const int32 Index = Batches.AddDefaulted();
	BatchIndex.Add(Key, Index);
	BatchFast.Add(Fast, Index);
	FDrawn& D = Batches[Index];
	D.bStatic = bStatic;
	if (!Owner) { return Index; }
	UInstancedStaticMeshComponent* C = WbRail::MakeInstances(Owner, Mesh, WbWeather::NumFloats, true);
	if (!C) { return Index; }
	C->SetHasPerInstancePrevTransforms(!bStatic);
	// The paint slots of this mesh tinted with the vehicle's colours (the slots carry only their dirt and detail).
	if (bPainted)
	{
		if (UStaticMesh* M = C->GetStaticMesh())
		{
			const TArray<FStaticMaterial>& Slots = M->GetStaticMaterials();
			// colour (16 Nov): Blender's exporter can leave a duplicate suffix on a slot's name ("m_car_paint.004", imported as
			// "m_car_paint_004"): without the suffix it is the sidecar's paint slot. Matching the exact name missed it, and every
			// car of a kind kept one authored colour instead of its own.
			const auto Unsuffixed = [](FName N)
			{
				FString Str = N.ToString();
				int32 Cut = Str.Len();
				while (Cut > 0 && FChar::IsDigit(Str[Cut - 1])) { --Cut; }
				if (Cut < Str.Len() && Cut > 0 && (Str[Cut - 1] == TCHAR('.') || Str[Cut - 1] == TCHAR('_'))) { Str.LeftInline(Cut - 1); }
				return FName(*Str);
			};
			for (int32 i = 0; i < Slots.Num(); ++i)
			{
				const FName S = Unsuffixed(Slots[i].MaterialSlotName), S2 = Unsuffixed(Slots[i].ImportedMaterialSlotName);
				const bool bA = !PaintSlot.IsNone() && (S == PaintSlot || S2 == PaintSlot);
				const bool bB = !PaintSlot2.IsNone() && (S == PaintSlot2 || S2 == PaintSlot2);
				if (!bA && !bB) { continue; }
				if (UMaterialInterface* Base = C->GetMaterial(i))
				{
					UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, Owner);
					Mid->SetVectorParameterValue(TEXT("Tint"), bA ? Colour : Colour2);
					C->SetMaterial(i, Mid);
				}
			}
		}
	}
	D.Component = C;
	return Index;
}

// joins (2026-11-16): where the road surfaces are drawn, a level crossing's road climbs to the rail tops (FWbRoadSurface::
// CrossingRise); the traffic rides over it with them instead of through the ballast.
static double CrossingRiseOn(const FWbRoadNet& Net, double X, double Y)
{
	if (!FWbRoadKit::bModulesOff) { return 0.0; }
	return FWbRoadSurface::CrossingRise(X, Y, [&Net](int32 TX, int32 TY)
	{
		const int32 I = Net.IndexAt(TX, TY);
		if (I == INDEX_NONE) { return 0; }
		const FWbRoadTile& T = Net.Tiles()[I];
		return !T.bCrossing ? 0 : T.Edges == (2 | 8) ? 1 : T.Edges == (1 | 4) ? 2 : 0;
	});
}

void FWbTraffic::ShowParked(FCar& Car, const AWbTerrain* Terrain)
{
	if (Car.Slots.Num() > 0 || !Kinds.IsValidIndex(Car.Kind)) { return; }
	const FKind& Kind = Kinds[Car.Kind];
	if (!Kind.bArt) { return; }   // stand-ins are drawn each frame with the moving ones
	const FVector Origin = WbRail::Origin();
	const auto Ground = [Terrain, this](const FVector2D& Q) { double Deck = 0.0; return Net.DeckAt(Q.X, Q.Y, Deck) ? Deck : (Terrain ? Terrain->HeightAt(Q.X, Q.Y) : 0.0) + CrossingRiseOn(Net, Q.X, Q.Y); };
	float Weather[WbWeather::NumFloats];
	const FWbAssetInfo* Info = FWbAssets::Get().Find(Kind.Asset);
	WbWeather::Fill(Weather, 0.5f, 1.0f, Info ? WbWeather::ForVehicle(*Info, Car.Uid * 2654435761u) : FWbWeatherInstance());
	const FKind::FPaint* Paint = Kind.PaintFor(Year, Car.Paint);
	const uint32 PaintKey = Paint ? uint32(Paint - Kind.Palette.GetData()) : 0u;
	const FLinearColor A = Paint ? Paint->A : FLinearColor::White, B = Paint ? Paint->B : FLinearColor::White;
	const auto Put = [&](FName Mesh, FName S1, FName S2, const FWbRailFrame& F)
	{
		const int32 Index = ArtBatch(Mesh, S1, S2, PaintKey, A, B, true);
		FDrawn& Batch = Batches[Index];
		const int32 Slot = Batch.Free.Num() > 0 ? Batch.Free.Pop(EAllowShrinking::No) : Batch.Count++;
		FDrawn::FPending& W = Batch.Pending.AddDefaulted_GetRef();
		W.Slot = Slot; W.Xf = F.ToUE(); W.bHide = false;
		FMemory::Memcpy(W.Custom, Weather, sizeof(float) * WbWeather::NumFloats);
		Car.Slots.Add(TPair<int32, int32>(Index, Slot));
	};
	// On the ground at both axles.
	const FVector2D Fr = Car.Pos - Car.Dir * Kind.FrontY, Re = Car.Pos - Car.Dir * Kind.RearY;
	const double ZF = Ground(Fr), ZR = Ground(Re);
	const double Z = ZR + (ZF - ZR) * (Kind.RearY / FMath::Max(Kind.Wheelbase, 0.5)) + (Car.bCourt ? 0.0 : FWbRoadKit::RideLift());
	const FVector Forward = FVector(Car.Dir.X, Car.Dir.Y, (ZF - ZR) / FMath::Max(Kind.Wheelbase, 0.5)).GetSafeNormal();
	// At a town street's kerb its near-side wheels stand on the raised footway: the body tilts up on that side.
	FVector Up = FVector::UpVector;
	double Lift = 0.0;
	if (!Car.bCourt && Car.Kerb != INDEX_NONE && Net.Tiles().IsValidIndex(Car.Kerb / 4) && Net.Tiles()[Car.Kerb / 4].Class >= 2 && Net.Tiles()[Car.Kerb / 4].Surface >= 2)
	{
		const double KerbH = 0.12, Track = FMath::Max(Kind.Width - 0.25, 1.0);
		const FVector Left(-Car.Dir.Y, Car.Dir.X, 0.0);
		Up = (FVector::UpVector - Left * (KerbH / Track)).GetSafeNormal();
		Lift = KerbH * 0.5;
	}
	const FWbRailFrame Body = FWbRailFrame::Facing(FVector(Car.Pos.X, Car.Pos.Y, Z + Lift) - Origin, Forward, Up);
	Put(Kind.Asset, Kind.PaintSlot, Kind.PaintSlot2, Body);
	for (const FKind::FWheel& W : Kind.Wheels)
	{
		FWbRailFrame F = Body.Child(W.At);
		F = W.bLeft ? F.AboutZ(UE_DOUBLE_PI).AboutX(-Car.Rolled / W.Radius) : F.AboutX(Car.Rolled / W.Radius);
		Put(W.Mesh, NAME_None, NAME_None, F);
	}
	if (!Kind.Trailer.IsNone())
	{
		const FVector Pin = Body.Point(Kind.Hitch) + Origin;
		const FVector2D TB = Car.TPos - Car.TDir * Kind.TrailerRearY;
		const FVector TForward = FVector(Car.TDir.X, Car.TDir.Y, (Pin.Z - Kind.Kingpin.Z - Ground(TB) - FWbRoadKit::RideLift()) / FMath::Max(Kind.TrailerRearY - Kind.Kingpin.Y, 1.0)).GetSafeNormal();
		FWbRailFrame Trailer = FWbRailFrame::Facing(Pin - Origin, TForward, FVector::UpVector);
		Trailer.O = Trailer.O - Trailer.X * Kind.Kingpin.X - Trailer.Y * Kind.Kingpin.Y - Trailer.Z * Kind.Kingpin.Z;
		Put(Kind.Trailer, Kind.TrailerPaintSlot, Kind.TrailerPaintSlot2, Trailer);
		for (const FKind::FWheel& W : Kind.TrailerWheels)
		{
			FWbRailFrame F = Trailer.Child(W.At);
			F = W.bLeft ? F.AboutZ(UE_DOUBLE_PI) : F;
			Put(W.Mesh, NAME_None, NAME_None, F);
		}
	}
	++ParkedChanged;
}

void FWbTraffic::HideParked(FCar& Car)
{
	for (const TPair<int32, int32>& S : Car.Slots)
	{
		if (!Batches.IsValidIndex(S.Key)) { continue; }
		FDrawn& Batch = Batches[S.Key];
		FDrawn::FPending& W = Batch.Pending.AddDefaulted_GetRef();
		W.Slot = S.Value; W.Xf = HiddenXf(); W.bHide = true;
		Batch.Free.Add(S.Value);
	}
	if (Car.Slots.Num() > 0) { ++ParkedChanged; }
	Car.Slots.Reset();
}

void FWbTraffic::FlushBatches()
{
	for (FDrawn& D : Batches)
	{
		UInstancedStaticMeshComponent* C = D.Component.Get();
		if (!C) { D.Pending.Reset(); D.Xf.Reset(); continue; }
		if (D.bStatic)
		{
			if (D.Pending.Num() == 0) { continue; }
			// Grow once to the places in use (new places come as hidden instances), then write only what changed.
			if (C->GetInstanceCount() < D.Count)
			{
				TArray<FTransform> More;
				More.Init(HiddenXf(), D.Count - C->GetInstanceCount());
				C->AddInstances(More, false, true);
			}
			for (const FDrawn::FPending& W : D.Pending)
			{
				C->UpdateInstanceTransform(W.Slot, W.Xf, true, false, true);
				if (!W.bHide) { C->SetCustomData(W.Slot, MakeArrayView(W.Custom, WbWeather::NumFloats), false); }
			}
			C->MarkRenderStateDirty();
			D.Pending.Reset();
			continue;
		}
		// Moving: the instances are kept (spare ones hidden), never cleared and added again; weathering written only for
		// the places whose vehicle changed, and those places moved without a smear.
		const int32 Want = D.Xf.Num();
		if (Want == 0 && D.Count == 0) { continue; }
		if (Want > D.Count)
		{
			const int32 NewCount = FMath::Max(Want + 16, D.Count * 5 / 4);
			TArray<FTransform> More;
			More.Init(HiddenXf(), NewCount - D.Count);
			C->AddInstances(More, false, true);
			D.Count = NewCount;
			D.WasIds.SetNumZeroed(NewCount);
		}
		bool bAnyShown = D.Shown > 0 || Want > 0;
		if (!bAnyShown) { continue; }
		for (int32 i = Want; i < FMath::Min(D.Shown, D.Count); ++i) { D.Xf.Add(HiddenXf()); D.Ids.Add(0); }
		// perf-gpu (v0.5c: jitter and smear on the roads): the previous transforms go with every update. Unreal 5.8's
		// update without them leaves each slot's previous transform where it was added, so the motion vectors were wrong
		// for every moving vehicle. A slot that holds the same vehicle as last frame moved from its last place; a slot
		// whose vehicle changed (or a hidden one) did not move.
		if (D.Xf.Num() > 0)
		{
			TArray<FTransform> Prev = D.Xf;
			for (int32 i = 0; i < Want; ++i)
			{
				if (D.LastXf.IsValidIndex(i) && D.WasIds.IsValidIndex(i) && D.WasIds[i] == D.Ids[i]) { Prev[i] = D.LastXf[i]; }
			}
			if (C->PerInstancePrevTransform.Num() == C->GetInstanceCount()) { C->BatchUpdateInstancesTransforms(0, D.Xf, Prev, true, true, false); }
			else { C->BatchUpdateInstancesTransforms(0, D.Xf, true, true, false); }
			D.LastXf = D.Xf;
		}
		for (int32 i = 0; i < Want; ++i)
		{
			if (D.WasIds.IsValidIndex(i) && D.WasIds[i] == D.Ids[i]) { continue; }
			C->SetCustomData(i, MakeArrayView(&D.Custom[i * WbWeather::NumFloats], WbWeather::NumFloats), false);
			D.WasIds[i] = D.Ids[i];
		}
		for (int32 i = Want; i < FMath::Min(D.Shown, D.Count); ++i) { D.WasIds[i] = 0; }
		D.Shown = Want;
		D.Xf.Reset(); D.Custom.Reset(); D.Ids.Reset();
	}
}

void FWbTraffic::Draw(double Alpha, const AWbTerrain* Terrain)
{
	for (FDrawn& D : Drawn) { D.Xf.Reset(); }
	const FVector Origin = WbRail::Origin();
	// Engine A (night 3): on a road bridge's deck the traffic drives at the deck, not on the river under it.
	const auto Ground = [Terrain, this](const FVector2D& Q) { double Deck = 0.0; return Net.DeckAt(Q.X, Q.Y, Deck) ? Deck : (Terrain ? Terrain->HeightAt(Q.X, Q.Y) : 0.0) + CrossingRiseOn(Net, Q.X, Q.Y); };
	// popin (night 5): wheels went on and off at 600 m, right at the game's view of a city
	// (a wheel there is 20 pixels through the long lens); now 1,500 m (8 pixels), brake lights and indicators 1,000 m.
	const double WheelsWithin = FWbTune::Get().F(TEXT("traffic.wheels_m"), 1500.0f);
	const double LampsWithin = FWbTune::Get().F(TEXT("traffic.lamps_m"), 1000.0f);
	const FVector2D Cam(CamMap.X, CamMap.Y);
	FleetLamps.Reset();
	LampClock = Clock;
	int32 DrawnCount = 0;
	for (int32 CarIndex = 0; CarIndex < Cars.Num(); ++CarIndex)
	{
		FCar& Car = Cars[CarIndex];
		if (!Car.bActive || Car.bLimbo || Car.State == ECar::Parked || Car.Path.Num() == 0) { continue; }
		const FKind& Kind = Kinds[Car.Kind];
		// Between its last two steps (a car stepped every fourth step is drawn between those).
		const double Since = double(FMath::Clamp<int64>(StepsDone - Car.SteppedAt, 0, Car.Every));
		const double A = FMath::Clamp((Since + Alpha) / double(Car.Every), 0.0, 1.0);
		const FVector2D P = FMath::Lerp(Car.WasPos, Car.Pos, A);
		FVector2D D = (Car.WasDir * (1.0 - A) + Car.Dir * A).GetSafeNormal();
		if (D.IsNearlyZero()) { D = Car.Dir; }
		const double CamDist = bHaveCam ? FVector::Distance(FVector(P.X, P.Y, CamMap.Z - CamHeight), CamMap) : 0.0;
		++DrawnCount;
		// On the ground at both axles (on a bridge's deck, the deck's road); the body leans about its roll height.
		const double Deck = Car.DeckZ > -1e8 && Car.WasDeckZ > -1e8 ? FMath::Lerp(Car.WasDeckZ, Car.DeckZ, A) : Car.DeckZ > -1e8 ? Car.DeckZ : Car.WasDeckZ;
		const auto GroundCar = [&Ground, Deck](const FVector2D& Q) { return Deck > -1e8 ? Deck : Ground(Q); };
		const FVector2D Fr = P - D * Kind.FrontY, Re = P - D * Kind.RearY;
		const double ZF = GroundCar(Fr), ZR = GroundCar(Re);
		const double Z = ZR + (ZF - ZR) * (Kind.RearY / FMath::Max(Kind.Wheelbase, 0.5)) + FWbRoadKit::RideLift();   // on the drawn road
		const FVector Forward = FVector(D.X, D.Y, (ZF - ZR) / FMath::Max(Kind.Wheelbase, 0.5)).GetSafeNormal();
		if (!Kind.bArt)
		{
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
			continue;
		}
		const FWbRailFrame Chassis = FWbRailFrame::Facing(FVector(P.X, P.Y, Z) - Origin, Forward, FVector::UpVector);
		const float Pitch = FMath::Lerp(Car.WasPitch, Car.Pitch, float(A)), Roll = FMath::Lerp(Car.WasRoll, Car.Roll, float(A));
		FWbRailFrame Body = Chassis.Child(FVector(0, 0, Kind.RollZ)).AboutX(double(Pitch)).AboutY(double(Roll));
		Body.O = Body.O - Body.Z * Kind.RollZ;
		const double Rolled = FMath::Lerp(Car.WasRolled, Car.Rolled, A);
		const float Steer = FMath::Lerp(Car.WasSteer, Car.Steer, float(A));
		const FKind::FPaint* Paint = Kind.PaintFor(Year, Car.Paint);
		const uint32 PaintKey = Paint ? uint32(Paint - Kind.Palette.GetData()) : 0u;
		const FLinearColor CA = Paint ? Paint->A : FLinearColor::White, CB = Paint ? Paint->B : FLinearColor::White;
		// Its weathering, worked out once.
		if (!Car.bWeather)
		{
			const FWbAssetInfo* Info = FWbAssets::Get().Find(Kind.Asset);
			WbWeather::Fill(Car.Weather, 0.5f, 1.0f, Info ? WbWeather::ForVehicle(*Info, Car.Uid * 2654435761u) : FWbWeatherInstance());
			Car.bWeather = true;
		}
		const float* Weather = Car.Weather;
		uint32 PartId = Car.Uid * 64u;
		const auto Put = [&](int32 Index, const FWbRailFrame& F)
		{
			FDrawn& Batch = Batches[Index];
			Batch.Xf.Add(F.ToUE());
			Batch.Custom.Append(Weather, WbWeather::NumFloats);
			Batch.Ids.Add(++PartId);
		};
		const bool bWheels = CamDist < WheelsWithin;
		const auto PutWheels = [&](const FWbRailFrame& Frame, const TArray<FKind::FWheel>& Wheels, bool bSteers)
		{
			if (!bWheels) { return; }
			for (const FKind::FWheel& W : Wheels)
			{
				FWbRailFrame F = Frame.Child(W.At);
				if (W.bSteer && bSteers) { F = F.AboutZ(-double(Steer)); }
				// A left wheel is the right one turned about Z: its own X runs the other way, so it turns back.
				F = W.bLeft ? F.AboutZ(UE_DOUBLE_PI).AboutX(-Rolled / W.Radius) : F.AboutX(Rolled / W.Radius);
				Put(ArtBatch(W.Mesh, NAME_None, NAME_None, 0, FLinearColor::White, FLinearColor::White), F);
			}
		};
		Put(ArtBatch(Kind.Asset, Kind.PaintSlot, Kind.PaintSlot2, PaintKey, CA, CB), Body);
		PutWheels(Chassis, Kind.Wheels, true);
		// modes (engine C): most working lorries are seen loaded
		if (Kind.Cargo.Num() && ((uint32(Car.Paint) * 2654435761u + uint32(Car.Town + 7) * 40503u) >> 8) % 10u < 7u)
		{
			PutCargoParts(Kind.Cargo, NAME_None, Car.Uid * 2246822519u, [&](const FKind::FWheel& Part) { Put(ArtBatch(Part.Mesh, NAME_None, NAME_None, 0, FLinearColor::White, FLinearColor::White), Body.Child(Part.At)); });
		}
		// roads-engine: signwriting, one per group by its seed (an optional group now and then without)
		PutSigns(Kind, Car.Uid * 2654435761u, false, [&](const FKind::FSign& Sg) { Put(ArtBatch(Sg.Mesh, NAME_None, NAME_None, 0, FLinearColor::White, FLinearColor::White), Body.Child(Sg.At)); });
		FWbRailFrame Trailer;
		const bool bTrailer = !Kind.Trailer.IsNone();
		if (bTrailer)
		{
			// The trailer: its kingpin on the tractor's hitch, its axles where they were dragged.
			const FVector Pin = Chassis.Point(Kind.Hitch) + Origin;
			FVector2D TD = (Car.WasTDir * (1.0 - A) + Car.TDir * A).GetSafeNormal();
			if (TD.IsNearlyZero()) { TD = D; }
			const FVector2D TB = FVector2D(Pin.X, Pin.Y) - TD * (Kind.TrailerRearY - Kind.Kingpin.Y);
			const FVector TForward = FVector(TD.X, TD.Y, (Pin.Z - Kind.Kingpin.Z - GroundCar(TB) - FWbRoadKit::RideLift()) / FMath::Max(Kind.TrailerRearY - Kind.Kingpin.Y, 1.0)).GetSafeNormal();
			Trailer = FWbRailFrame::Facing(Pin - Origin, TForward, FVector::UpVector);
			Trailer.O = Trailer.O - Trailer.X * Kind.Kingpin.X - Trailer.Y * Kind.Kingpin.Y - Trailer.Z * Kind.Kingpin.Z;
			Put(ArtBatch(Kind.Trailer, Kind.TrailerPaintSlot, Kind.TrailerPaintSlot2, PaintKey, CA, CB), Trailer);
			PutWheels(Trailer, Kind.TrailerWheels, false);
		}
		// Brake lights and indicators near the camera.
		if (CamDist < LampsWithin && FleetLamps.Num() < 400 && (Car.bBrakeLit || Car.Blink != 0))
		{
			const bool bBlinkOn = FMath::Fmod(LampClock + double(Car.Uid % 7) * 0.09, 0.75) < 0.38;
			const auto Lamps = [&](const FWbRailFrame& Frame, FName Asset)
			{
				const FWbAssetInfo* AI = FWbAssets::Get().Find(Asset);
				if (!AI) { return; }
				for (const TPair<FName, FVector>& L : AI->Anchors)
				{
					const FString N = L.Key.ToString();
					if (Car.bBrakeLit && N.StartsWith(TEXT("light_brake"))) { FleetLamps.Add({ Frame.Point(L.Value) + Origin, FLinearColor(1.0f, 0.04f, 0.02f), 9.0f, 0.35f }); }
					else if (bBlinkOn && Car.Blink != 0 && N.StartsWith(TEXT("indicator")))
					{
						const bool bNear = N.EndsWith(TEXT("l"));   // indicator_fl, _rl: the near (left) side
						if ((bNear && Car.Blink > 0) || (!bNear && Car.Blink < 0)) { FleetLamps.Add({ Frame.Point(L.Value) + Origin, FLinearColor(1.0f, 0.45f, 0.02f), 10.0f, 0.3f }); }
					}
				}
			};
			Lamps(Body, Kind.Asset);
			if (bTrailer) { Lamps(Trailer, Kind.Trailer); }
		}
	}
	Stats.Drawn = DrawnCount;
	DrawFleet(Terrain);   // modes (engine C): the player's buses and lorries
	// The parked cars of towns that just came near, or just went (written per instance).
	FlushBatches();
	// Stand-ins (kinds without art): a box component per kind.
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

// >>> modes (engine C, night 3); roads-engine: the axles dragged as the town's are, the second paint tone
void FWbTraffic::DrawFleet(const AWbTerrain* Terrain)
{
	if (Fleet.Num() == 0) { FleetStates.Reset(); return; }
	const FVector Origin = WbRail::Origin();
	static TSet<FName> Logged;
	for (const FFleetCar& Car : Fleet)
	{
		if (!Car.bVisible) { continue; }
		const int32* KindAt = KindIndex.Find(Car.Asset);
		const FKind* Found = KindAt ? &Kinds[*KindAt] : nullptr;
		if (!Found || !Found->bArt)
		{
			if (!Logged.Contains(Car.Asset)) { Logged.Add(Car.Asset); UE_LOG(LogWb, Warning, TEXT("LogWb: traffic: the player's vehicle %s has no road-vehicle art imported; not drawn"), *Car.Asset.ToString()); }
			continue;
		}
		const FKind& Kind = *Found;
		// Onto the ambient cars' own lane: the difference between our way point and the core's middle moves the whole vehicle.
		FVector Shift = FVector::ZeroVector;
		// (roads-engine: on the core's lanes the town traffic drives the same lines as the core's vehicles: no shift, which
		// would pull a bus off the kerb the core eases it to at a stop)
		if (Car.Middle.bValid && !bCoreLanes)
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
		const double CoreZ = Car.Pos.Z;
		const bool bDeck = Car.Middle.DeckM >= 0.0 || (Terrain && CoreZ - Terrain->HeightAt(Car.Pos.X, Car.Pos.Y) > 1.0);
		const auto Ground2 = [Terrain, bDeck, CoreZ, this](const FVector2D& Q)
		{
			double Deck = 0.0;
			if (Net.DeckAt(Q.X, Q.Y, Deck)) { return Deck; }
			return (Terrain && !bDeck) ? Terrain->HeightAt(Q.X, Q.Y) + CrossingRiseOn(Net, Q.X, Q.Y) : CoreZ;
		};
		FVector2D F2 = FVector2D(Car.Forward.X, Car.Forward.Y).GetSafeNormal();
		if (F2.IsNearlyZero()) { F2 = FVector2D(0, 1); }
		// The core's middle is between its guides (the axles): its front axle runs on the lane; the rear axle and the
		// trailer are dragged after it, so it cuts a corner as the town's vehicles do and never slides.
		const FVector2D Mid = FVector2D(Car.Pos.X + Shift.X, Car.Pos.Y + Shift.Y);
		const FVector2D Front = Mid + F2 * (Kind.Wheelbase * 0.5);
		FFleetState& St = FleetStates.FindOrAdd(Car.Id);
		const bool bFresh = St.Seen <= 0.0 || FVector2D::Distance(St.Front, Front) > 4.0;
		if (bFresh)
		{
			St.Front = Front; St.Rear = Front - F2 * Kind.Wheelbase; St.Lane = F2;
			St.TRear = St.Rear + F2 * (Kind.RearY - Kind.Hitch.Y) - F2 * FMath::Max(Kind.TrailerRearY - Kind.Kingpin.Y, 1.0);
		}
		{
			const FVector2D Moved = Front - St.Front;
			const double Run = Moved.Size();
			const int32 N = FMath::Clamp(FMath::CeilToInt32(Run / 0.25), 1, 20);
			for (int32 k = 1; k <= N; ++k)
			{
				const FVector2D Fk = St.Front + Moved * (double(k) / N);
				const FVector2D Bk = Fk - St.Rear;
				if (Bk.SizeSquared() > 1e-8) { St.Rear = Fk - Bk.GetSafeNormal() * Kind.Wheelbase; }
				if (!Kind.Trailer.IsNone())
				{
					const FVector2D Body = (Fk - St.Rear).GetSafeNormal();
					const FVector2D Pin = St.Rear + Body * (Kind.RearY - Kind.Hitch.Y);
					const FVector2D TB = Pin - St.TRear;
					if (TB.SizeSquared() > 1e-8) { St.TRear = Pin - TB.GetSafeNormal() * FMath::Max(Kind.TrailerRearY - Kind.Kingpin.Y, 1.0); }
				}
			}
			if (Run > 0.01) { St.Lane = (St.Lane * 0.5 + Moved / Run * 0.5).GetSafeNormal(); }   // the way the front axle runs
			St.Front = Front;
			St.Seen = Clock;
		}
		FVector2D Body2 = (St.Front - St.Rear).GetSafeNormal();
		if (Body2.IsNearlyZero()) { Body2 = F2; }
		const double Angle = FMath::Atan2(Body2.X * St.Lane.Y - Body2.Y * St.Lane.X, FVector2D::DotProduct(Body2, St.Lane));
		St.Steer += (float(FMath::Clamp(Angle, -Kind.MaxSteer, Kind.MaxSteer)) - St.Steer) * 0.5f;
		const FVector2D P = St.Rear + Body2 * Kind.RearY;
		const FVector2D Fr = P - Body2 * Kind.FrontY, Re = P - Body2 * Kind.RearY;
		const double ZF = Ground2(Fr), ZR = Ground2(Re);
		const double Z = ZR + (ZF - ZR) * (Kind.RearY / FMath::Max(Kind.Wheelbase, 0.5)) + FWbRoadKit::RideLift();
		const FVector Forward = FVector(Body2.X, Body2.Y, (ZF - ZR) / FMath::Max(Kind.Wheelbase, 0.5)).GetSafeNormal();
		const FWbRailFrame Body = FWbRailFrame::Facing(FVector(P.X, P.Y, Z) - Origin, Forward, FVector::UpVector);
		const uint32 PaintKey = 1000u + uint32(Car.Company & 255);   // the company's colours: one batch per company and mesh
		float Weather[WbWeather::NumFloats];
		const FWbAssetInfo* Info = FWbAssets::Get().Find(Kind.Asset);
		WbWeather::Fill(Weather, 0.5f, 1.0f, Info ? WbWeather::ForVehicle(*Info, Car.Id * 2654435761u) : FWbWeatherInstance());
		uint32 PartId = 0x80000000u | (Car.Id * 64u);
		const auto Put = [&](int32 Index, const FWbRailFrame& Xf) { FDrawn& B = Batches[Index]; B.Xf.Add(Xf.ToUE()); B.Custom.Append(Weather, WbWeather::NumFloats); B.Ids.Add(++PartId); };
		const auto PutWheels = [&](const FWbRailFrame& Frame, const TArray<FKind::FWheel>& Wheels, bool bSteers)
		{
			for (const FKind::FWheel& W : Wheels)
			{
				FWbRailFrame Fr2 = Frame.Child(W.At);
				if (W.bSteer && bSteers) { Fr2 = Fr2.AboutZ(-double(St.Steer)); }
				Fr2 = W.bLeft ? Fr2.AboutZ(UE_DOUBLE_PI).AboutX(-Car.Rolled / W.Radius) : Fr2.AboutX(Car.Rolled / W.Radius);
				Put(ArtBatch(W.Mesh, NAME_None, NAME_None, 0, FLinearColor::White, FLinearColor::White), Fr2);
			}
		};
		Put(ArtBatch(Kind.Asset, Kind.PaintSlot, Kind.PaintSlot2, PaintKey, Car.Livery, Car.Livery2), Body);
		PutWheels(Body, Kind.Wheels, true);
		// Its load on the bed (the art's bed anchor: the floor's middle), when it carries something.
		const auto PutLoad = [&](const FWbRailFrame& Frame, FName Asset, FName Mesh, int32 Count)
		{
			const FWbAssetInfo* AI = FWbAssets::Get().Find(Asset);
			const FVector* Bed = AI ? AI->Anchors.Find(FName(TEXT("bed"))) : nullptr;
			if (!Bed || Mesh.IsNone() || !WbRail::FindMesh(Mesh)) { return; }
			double BedLen = 6.0;
			if (AI->Sidecar.IsValid()) { AI->Sidecar->TryGetNumberField(TEXT("bed_length"), BedLen); }
			for (int32 k = 0; k < Count; ++k)
			{
				const double Y = Count > 1 ? (k - (Count - 1) * 0.5) * (BedLen / Count) : 0.0;
				Put(ArtBatch(Mesh, NAME_None, NAME_None, 0, FLinearColor::White, FLinearColor::White), Frame.Child(*Bed + FVector(0.0, Y, 0.0)));
			}
		};
		if (!Car.Load.IsNone() && Kind.Cargo.Num()) { PutCargoParts(Kind.Cargo, Car.Cargo, Car.Id * 2246822519u, [&](const FKind::FWheel& Part) { Put(ArtBatch(Part.Mesh, NAME_None, NAME_None, 0, FLinearColor::White, FLinearColor::White), Body.Child(Part.At)); }); }
		else if (!Car.Load.IsNone() && Kind.Trailer.IsNone()) { PutLoad(Body, Kind.Asset, Car.Load, 1); }
		PutSigns(Kind, Car.Id * 2654435761u, true, [&](const FKind::FSign& Sg) { Put(ArtBatch(Sg.Mesh, NAME_None, NAME_None, 0, FLinearColor::White, FLinearColor::White), Body.Child(Sg.At)); });
		// Brake lights while it slows or stands; the near-side indicators blinking while it stands at its stop, the off-side
		// ones as it pulls away (keep left: the kerb is on the left).
		const auto Lamps = [&](const FWbRailFrame& Frame, FName Asset)
		{
			const FWbAssetInfo* AI = FWbAssets::Get().Find(Asset);
			if (!AI) { return; }
			const bool bBrake = Car.State == 5 || Car.State == 7 || Car.State == 8 || Car.State == 9;
			const bool bBlinkOn = FMath::Fmod(LampClock + double(Car.Id % 5) * 0.11, 0.8) < 0.4;
			const bool bLeft = Car.State == 8 && bBlinkOn, bRight = Car.State == 6 && bBlinkOn;
			for (const TPair<FName, FVector>& L : AI->Anchors)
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
			const FVector Pin = Body.Point(Kind.Hitch) + Origin;   // the kingpin sits on the tractor's hitch
			FVector2D TD = (FVector2D(Pin.X, Pin.Y) - St.TRear).GetSafeNormal();
			if (TD.IsNearlyZero()) { TD = Body2; }
			const double Reach = FMath::Max(Kind.TrailerRearY - Kind.Kingpin.Y, 1.0);
			const double TZ = Ground2(FVector2D(Pin.X, Pin.Y) - TD * Reach) + FWbRoadKit::RideLift();
			const FVector TForward = FVector(TD.X, TD.Y, (Pin.Z - Kind.Kingpin.Z - TZ) / Reach).GetSafeNormal();
			FWbRailFrame Trailer = FWbRailFrame::Facing(Pin - Origin, TForward, FVector::UpVector);
			Trailer.O = Trailer.O - Trailer.X * Kind.Kingpin.X - Trailer.Y * Kind.Kingpin.Y - Trailer.Z * Kind.Kingpin.Z;
			Put(ArtBatch(Kind.Trailer, Kind.TrailerPaintSlot, Kind.TrailerPaintSlot2, PaintKey, Car.Livery, Car.Livery2), Trailer);
			PutWheels(Trailer, Kind.TrailerWheels, false);
			Lamps(Trailer, Kind.Trailer);
		}
	}
	// Forget vehicles not seen for a while (sold, in a depot).
	for (auto It = FleetStates.CreateIterator(); It; ++It) { if (Clock - It.Value().Seen > 5.0) { It.RemoveCurrent(); } }
}
// <<< modes

// >>> roads-engine: the life system's people and animals on foot, for the traffic to stop for (reads only)
void AWbLife::GetWalkers(const FVector2D& Around, double Radius, TArray<FVector4d>& Out) const
{
	const double R2 = Radius * Radius;
	for (const FAgent& A : Agents)
	{
		if (A.Now.bHidden || A.bOnWater || A.Role == ERole::Bird || A.Role == ERole::Duck || A.Role == ERole::Seated || A.Role == ERole::Thing) { continue; }
		if (FVector2D::DistSquared(A.Now.Pos, Around) > R2) { continue; }
		const FVector2D V = (A.Now.Pos - A.Was.Pos);
		Out.Add(FVector4d(A.Now.Pos.X, A.Now.Pos.Y, V.X, V.Y));
	}
}
// <<< roads-engine
