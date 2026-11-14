#include "WbMaglev.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbRailAssets.h"
#include "WbTune.h"
#include "WbWeather.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"

namespace
{
	const double kStep = 1.0;   // metres between samples of the line

	uint32 Mix(uint32 A, uint32 B)
	{
		uint32 H = A * 2654435761u ^ (B + 0x9E3779B9u + (A << 6) + (A >> 2));
		H ^= H >> 15; H *= 2246822519u; H ^= H >> 13;
		return H;
	}
	float U01(uint32 H) { return float(H & 0xFFFFFF) / float(0x1000000); }

	/** A box filter over a window that narrows toward the ends, so the ends stay where they are. */
	template <typename T>
	void Smooth(TArray<T>& V, int32 Half, int32 Passes)
	{
		const int32 N = V.Num();
		if (N < 3 || Half < 1) { return; }
		TArray<T> Sum;
		Sum.SetNum(N + 1);
		for (int32 Pass = 0; Pass < Passes; ++Pass)
		{
			Sum[0] = T(0);
			for (int32 i = 0; i < N; ++i) { Sum[i + 1] = Sum[i] + V[i]; }
			for (int32 i = 1; i + 1 < N; ++i)
			{
				const int32 H = FMath::Min3(Half, i, N - 1 - i);
				V[i] = (Sum[i + H + 1] - Sum[i - H]) / double(2 * H + 1);
			}
		}
	}

	bool CanBend(const UStaticMesh* Mesh)
	{
		// The railway's bend lives in one master (M_AssetBend): a mesh whose first slot hangs off it can be curved per instance.
		const UMaterialInterface* M = Mesh && Mesh->GetStaticMaterials().Num() > 0 ? Mesh->GetMaterial(0) : nullptr;
		const UMaterial* Base = M ? M->GetMaterial() : nullptr;
		return Base && Base->GetName().Contains(TEXT("Bend"));
	}

	/** glass_clear (glass people see through: edge screens, balustrades, lift shafts) gets the look's translucent glass. */
	int32 ClearGlass(UInstancedStaticMeshComponent* C)
	{
		static UMaterialInterface* Glass = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Look/M_WbLookGlassClear.M_WbLookGlassClear"));
		const UStaticMesh* Mesh = C ? C->GetStaticMesh() : nullptr;
		if (!Glass || !Mesh) { return 0; }
		int32 Done = 0;
		for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
		{
			if (Mesh->GetStaticMaterials()[Slot].MaterialSlotName.ToString().StartsWith(TEXT("glass_clear"))) { C->SetMaterial(Slot, Glass); ++Done; }
		}
		return Done;
	}

	void AddOne(UInstancedStaticMeshComponent* C, const FTransform& Xf, const float* Custom)
	{
		const int32 Index = C->AddInstance(Xf, true);
		if (Custom && C->NumCustomDataFloats > 0) { C->SetCustomData(Index, MakeArrayView(Custom, C->NumCustomDataFloats), false); }
	}
}

bool FWbMaglev::Load(const FString& RouteFile, TFunctionRef<double(double, double)> Ground, double MapSizeM)
{
	const FWbTune& T = FWbTune::Get();
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *RouteFile)) { return false; }
	// The route file: "#" comments; a control point is "point X Y" (metres, x east, y north);
	// "station X Y BEARING" is the middle of the station and the compass bearing of its track;
	// "height H" the running surface above the land. Unknown words are skipped.
	TArray<FVector2D> Control;
	double Scale = 1.0;
	for (FString Line : Lines)
	{
		int32 Hash;
		if (Line.FindChar(TEXT('#'), Hash)) { Line.LeftInline(Hash); }
		Line.ReplaceInline(TEXT(","), TEXT(" "));
		TArray<FString> Tok;
		Line.ParseIntoArrayWS(Tok);
		if (Tok.Num() == 0) { continue; }
		const FString Key = Tok[0].ToLower();
		if (Key == TEXT("units") && Tok.Num() >= 2) { Scale = Tok[1].ToLower().StartsWith(TEXT("tile")) ? 8.0 : 1.0; }
		else if ((Key == TEXT("point") || Key == TEXT("p") || Key == TEXT("control") || Key == TEXT("node")) && Tok.Num() >= 3) { Control.Add(FVector2D(FCString::Atod(*Tok[1]), FCString::Atod(*Tok[2])) * Scale); }
		else if (Key == TEXT("station") && Tok.Num() >= 3)
		{
			int32 First = 1;
			while (First < Tok.Num() && !Tok[First].IsNumeric()) { ++First; }      // a name may come first
			if (First + 1 < Tok.Num())
			{
				StationPos = FVector(FCString::Atod(*Tok[First]) * Scale, FCString::Atod(*Tok[First + 1]) * Scale, 0.0);
				StationBearing = First + 2 < Tok.Num() ? FCString::Atod(*Tok[First + 2]) : 90.0;
				bHaveStation = true;
			}
		}
		else if ((Key == TEXT("height") || Key == TEXT("clearance")) && Tok.Num() >= 2) { RunHeight = FCString::Atod(*Tok[1]); }
		else if (Tok.Num() >= 2 && Tok[0].IsNumeric() && Tok[1].IsNumeric()) { Control.Add(FVector2D(FCString::Atod(*Tok[0]), FCString::Atod(*Tok[1])) * Scale); }
	}
	if (Control.Num() < 2) { return false; }
	RunHeight = T.F(TEXT("maglev.height_m"), float(RunHeight));

	// The line leaves the county: an end that lies inside the map is carried on straight until it is well beyond the edge.
	if (MapSizeM > 0.0)
	{
		const double Beyond = T.F(TEXT("maglev.beyond_m"), 420.0f);
		const auto Extend = [&](const FVector2D& End, const FVector2D& Before)
		{
			const FVector2D Dir = (End - Before).GetSafeNormal();
			FVector2D P = End;
			for (int32 i = 0; i < 400 && P.X > -Beyond && P.X < MapSizeM + Beyond && P.Y > -Beyond && P.Y < MapSizeM + Beyond; ++i) { P += Dir * 16.0; }
			return P;
		};
		const FVector2D A = Extend(Control[0], Control[1]), B = Extend(Control.Last(), Control[Control.Num() - 2]);
		if (!A.Equals(Control[0], 1.0)) { Control.Insert(A, 0); }
		if (!B.Equals(Control.Last(), 1.0)) { Control.Add(B); }
	}

	// Every corner becomes an arc of the largest radius that fits, up to the line's own.
	const double Radius = T.F(TEXT("maglev.radius_m"), 700.0f);
	TArray<FVector2D> Dense;
	Dense.Add(Control[0]);
	for (int32 i = 1; i + 1 < Control.Num(); ++i)
	{
		const FVector2D A = Control[i - 1], B = Control[i], C = Control[i + 1];
		const double L0 = (B - A).Size(), L1 = (C - B).Size();
		if (L0 < 0.5 || L1 < 0.5) { continue; }
		const FVector2D D0 = (B - A) / L0, D1 = (C - B) / L1;
		const double Theta = FMath::Acos(FMath::Clamp(FVector2D::DotProduct(D0, D1), -1.0, 1.0));
		if (Theta < 0.002) { Dense.Add(B); continue; }
		const double TanHalf = FMath::Tan(Theta * 0.5);
		const double Reach = FMath::Min3(Radius * TanHalf, 0.48 * L0, 0.48 * L1);
		const double R = Reach / TanHalf;
		const double Side = (D0.X * D1.Y - D0.Y * D1.X) >= 0.0 ? 1.0 : -1.0;      // + = the line turns left
		const FVector2D Start = B - D0 * Reach;
		const FVector2D Centre = Start + FVector2D(-D0.Y, D0.X) * (R * Side);
		const FVector2D Arm = Start - Centre;
		const int32 Steps = FMath::Max(2, FMath::CeilToInt32(Theta * R / 2.0));
		for (int32 k = 0; k <= Steps; ++k)
		{
			const double Ang = Theta * Side * double(k) / Steps;
			const double Cs = FMath::Cos(Ang), Sn = FMath::Sin(Ang);
			Dense.Add(Centre + FVector2D(Arm.X * Cs - Arm.Y * Sn, Arm.X * Sn + Arm.Y * Cs));
		}
	}
	Dense.Add(Control.Last());

	// One sample a metre.
	TArray<FVector2D> Flat;
	Flat.Add(Dense[0]);
	double Carry = 0.0;
	for (int32 i = 0; i + 1 < Dense.Num(); ++i)
	{
		const FVector2D A = Dense[i], B = Dense[i + 1];
		const double L = (B - A).Size();
		if (L < 1e-6) { continue; }
		double D = kStep - Carry;
		while (D <= L) { Flat.Add(A + (B - A) * (D / L)); D += kStep; }
		Carry = L - (D - kStep);
	}
	if (Flat.Num() < 64) { return false; }
	// Eased into its curves: the arcs' ends are rounded off over a few tens of metres (straights stay straight).
	Smooth(Flat, FMath::RoundToInt32(T.F(TEXT("maglev.ease_m"), 44.0f) * 0.5f), 3);

	const int32 N = Flat.Num();
	Length = (N - 1) * kStep;
	// The station: where the line passes nearest to its place.
	StationAt = -1.0;
	if (bHaveStation)
	{
		double Best = 1e18;
		int32 At = 0;
		for (int32 i = 0; i < N; ++i)
		{
			const double D = FVector2D::DistSquared(Flat[i], FVector2D(StationPos.X, StationPos.Y));
			if (D < Best) { Best = D; At = i; }
		}
		if (Best < FMath::Square(60.0)) { StationAt = At * kStep; }
		else { UE_LOG(LogWb, Warning, TEXT("LogWb: maglev: the station at %.0f, %.0f is %.0f m from the line: no station"), StationPos.X, StationPos.Y, FMath::Sqrt(Best)); bHaveStation = false; }
	}

	// Its level: a set height over the highest land near by, smoothed into long vertical curves, and dead level through the station.
	TArray<double> G, H;
	G.SetNum(N);
	H.SetNum(N);
	for (int32 i = 0; i < N; ++i) { G[i] = Ground(Flat[i].X, Flat[i].Y); }
	const int32 Near = 24;
	for (int32 i = 0; i < N; ++i)
	{
		double Top = G[i];
		for (int32 j = FMath::Max(0, i - Near); j <= FMath::Min(N - 1, i + Near); j += 4) { Top = FMath::Max(Top, G[j]); }
		H[i] = Top + RunHeight;
	}
	Smooth(H, FMath::RoundToInt32(T.F(TEXT("maglev.level_m"), 110.0f) * 0.5f), 3);
	for (int32 i = 0; i < N; ++i) { H[i] = FMath::Max(H[i], G[i] + RunHeight - 2.5); }
	Smooth(H, 14, 2);
	if (StationAt >= 0.0)
	{
		const int32 Mid = FMath::RoundToInt32(StationAt);
		// The station's art stands on level ground RunHeight below its platforms. Where the land slopes under it, it is
		// seated by its concourse end (the -Y end, where the pavilions and the forecourt meet the ground): the other end
		// then meets rising ground or stands on taller columns. maglev.station_level = 0 seats it by its middle instead.
		const double FrontSign = T.F(TEXT("maglev.station_front"), -1.0f) > 0.0f ? 1.0 : -1.0;
		const int32 Concourse = FMath::Clamp(Mid + FMath::RoundToInt32(FrontSign * T.F(TEXT("maglev.concourse_y_m"), 38.8f)), 0, N - 1);
		const double Level = (T.F(TEXT("maglev.station_level"), 1.0f) > 0.5f ? G[Concourse] : G[Mid]) + RunHeight;
		const double Flat0 = 62.0, Ramp = T.F(TEXT("maglev.station_ramp_m"), 140.0f);
		for (int32 i = 0; i < N; ++i)
		{
			const double D = FMath::Abs(double(i - Mid));
			if (D < Flat0 + Ramp) { H[i] = FMath::Lerp(Level, H[i], FMath::SmoothStep(Flat0, Flat0 + Ramp, D)); }
		}
		StationPos = FVector(Flat[Mid].X, Flat[Mid].Y, Level);
	}
	Pos.SetNum(N);
	Tan.SetNum(N);
	Curv.SetNum(N);
	for (int32 i = 0; i < N; ++i) { Pos[i] = FVector(Flat[i].X, Flat[i].Y, H[i]); }
	for (int32 i = 0; i < N; ++i) { Tan[i] = (Pos[FMath::Min(i + 1, N - 1)] - Pos[FMath::Max(i - 1, 0)]).GetSafeNormal(); }
	const int32 Span = 5;
	for (int32 i = 0; i < N; ++i)
	{
		const FVector A = Tan[FMath::Max(i - Span, 0)], B = Tan[FMath::Min(i + Span, N - 1)];
		const int32 Count = FMath::Min(i + Span, N - 1) - FMath::Max(i - Span, 0);
		Curv[i] = Count > 0 ? float(FMath::FindDeltaAngleRadians(FMath::Atan2(A.Y, A.X), FMath::Atan2(B.Y, B.X)) / (Count * kStep)) : 0.0f;
	}

	Profile(false, Out);
	Profile(true, Back);
	const double Wait = T.F(TEXT("maglev.turnaround_s"), 25.0f);
	Period = Out.Duration + Back.Duration + 2.0 * Wait;
	DepartOut = Out.Depart;
	CycleTime = 0.0;

	double Tightest = 0.0, Steepest = 0.0, Tallest = 0.0, Lowest = 1e9;
	int32 SteepAt = 0;
	for (int32 i = 0; i < N; ++i)
	{
		Tightest = FMath::Max(Tightest, double(FMath::Abs(Curv[i])));
		if (FMath::Abs(Tan[i].Z) > Steepest) { Steepest = FMath::Abs(Tan[i].Z); SteepAt = i; }
		if (Flat[i].X > 0 && Flat[i].X < MapSizeM && Flat[i].Y > 0 && Flat[i].Y < MapSizeM) { Tallest = FMath::Max(Tallest, H[i] - G[i]); Lowest = FMath::Min(Lowest, H[i] - G[i]); }
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: maglev: line of %.0f m from %d control points; tightest curve %.0f m radius, steepest %.1f %%, running surface %.1f to %.1f m over the land; station at %.0f m (%s)"),
		Length, Control.Num(), Tightest > 1e-6 ? 1.0 / Tightest : 0.0, Steepest * 100.0, Lowest, Tallest, StationAt, bHaveStation ? TEXT("yes") : TEXT("none"));
	UE_LOG(LogWb, Display, TEXT("LogWb: maglev: steepest at %.0f m along (%.0f, %.0f); land there %.1f, running surface %.1f"), SteepAt * kStep, Flat[SteepAt].X, Flat[SteepAt].Y, G[SteepAt], H[SteepAt]);
	return true;
}

void FWbMaglev::At(double S, FVector& OutPos, FVector& OutTan) const
{
	const int32 N = Pos.Num();
	if (N < 2) { OutPos = FVector::ZeroVector; OutTan = FVector::ForwardVector; return; }
	if (S <= 0.0) { OutTan = Tan[0]; OutPos = Pos[0] + Tan[0] * S; return; }
	if (S >= Length) { OutTan = Tan[N - 1]; OutPos = Pos[N - 1] + Tan[N - 1] * (S - Length); return; }
	const double F = S / kStep;
	const int32 I = FMath::Min(FMath::FloorToInt32(F), N - 2);
	const double U = F - I;
	OutPos = FMath::Lerp(Pos[I], Pos[I + 1], U);
	OutTan = FMath::Lerp(Tan[I], Tan[I + 1], U).GetSafeNormal();
}

// A trip from one end of the line to the other: in at line speed, down for every curve, a stop at
// the station, and away. Distances are along the trip (for the trip back, from the far end).
void FWbMaglev::Profile(bool bReverse, FTrip& Trip) const
{
	const FWbTune& T = FWbTune::Get();
	const int32 N = Pos.Num();
	const double Vmax = T.F(TEXT("maglev.kmh"), 300.0f) / 3.6;
	const double Accel = T.F(TEXT("maglev.accel"), 1.25f), Brake = T.F(TEXT("maglev.brake"), 1.15f);
	const double Lateral = T.F(TEXT("maglev.lateral"), 2.6f);      // what the cant and the passengers take in a curve, m/s2
	const double Dwell = T.F(TEXT("maglev.dwell_s"), 24.0f);
	TArray<float>& V = Trip.Vel;
	V.SetNum(N);
	const auto Line = [&](int32 j) { return bReverse ? N - 1 - j : j; };
	for (int32 j = 0; j < N; ++j)
	{
		const double K = FMath::Abs(double(Curv[Line(j)]));
		V[j] = float(FMath::Min(Vmax, K > 1e-6 ? FMath::Sqrt(Lateral / K) : Vmax));
	}
	Trip.StopAt = StationAt >= 0.0 ? (bReverse ? N - 1 - FMath::RoundToInt32(StationAt / kStep) : FMath::RoundToInt32(StationAt / kStep)) : -1;
	if (Trip.StopAt >= 0) { V[Trip.StopAt] = 0.0f; }
	for (int32 j = 0; j + 1 < N; ++j) { V[j + 1] = FMath::Min(V[j + 1], float(FMath::Sqrt(double(V[j]) * V[j] + 2.0 * Accel * kStep))); }
	for (int32 j = N - 2; j >= 0; --j) { V[j] = FMath::Min(V[j], float(FMath::Sqrt(double(V[j + 1]) * V[j + 1] + 2.0 * Brake * kStep))); }
	Trip.Time.SetNum(N);
	double Clock = 0.0;
	Trip.Arrive = Trip.Depart = 0.0;
	for (int32 j = 0; j < N; ++j)
	{
		Trip.Time[j] = float(Clock);
		if (j == Trip.StopAt) { Trip.Arrive = Clock; Clock += Dwell; Trip.Depart = Clock; }
		if (j + 1 < N) { Clock += 2.0 * kStep / FMath::Max(double(V[j]) + V[j + 1], 0.4); }
	}
	Trip.Duration = Clock;
}

double FWbMaglev::TripDistance(const FTrip& Trip, double Seconds) const
{
	const int32 N = Trip.Time.Num();
	if (N < 2) { return 0.0; }
	if (Seconds <= 0.0) { return 0.0; }
	if (Seconds >= Trip.Duration) { return (N - 1) * kStep; }
	int32 Lo = 0, Hi = N - 1;
	if (Trip.StopAt >= 0)
	{
		if (Seconds >= Trip.Arrive && Seconds <= Trip.Depart) { return Trip.StopAt * kStep; }
		if (Seconds < Trip.Arrive) { Hi = Trip.StopAt; } else { Lo = Trip.StopAt; }
	}
	// The time at a sample after the stop includes the dwell; at the stop itself it is the arrival.
	const auto TimeAt = [&](int32 j) { return (j == Trip.StopAt && Lo == Trip.StopAt) ? Trip.Depart : double(Trip.Time[j]); };
	while (Hi - Lo > 1)
	{
		const int32 Mid = (Lo + Hi) / 2;
		if (TimeAt(Mid) <= Seconds) { Lo = Mid; } else { Hi = Mid; }
	}
	const double T0 = TimeAt(Lo), T1 = TimeAt(Hi);
	const double U = T1 > T0 ? FMath::Clamp((Seconds - T0) / (T1 - T0), 0.0, 1.0) : 0.0;
	// Within a metre the train moves at a steady change of speed: place it by its speeds at the two ends.
	const double V0 = Trip.Vel[Lo], V1 = Trip.Vel[Hi];
	const double Dt = T1 - T0, Tt = U * Dt;
	const double A = Dt > 1e-6 ? (V1 - V0) / Dt : 0.0;
	const double D = FMath::Clamp(V0 * Tt + 0.5 * A * Tt * Tt, 0.0, kStep);
	return Lo * kStep + D;
}

void FWbMaglev::SetTime(double MaglevSeconds)
{
	CycleTime = FMath::Fmod(MaglevSeconds + DepartOut, Period);
	if (CycleTime < 0.0) { CycleTime += Period; }
	bFirstPlace = true;      // a jump: nothing has a previous place
	Place();
}

void FWbMaglev::Tick(double DeltaSeconds)
{
	if (!bBuilt) { return; }
	const double Before = TrainS;
	CycleTime = FMath::Fmod(CycleTime + DeltaSeconds, Period);
	Place();
	Speed = DeltaSeconds > 1e-6 && !bFirstPlace ? FMath::Abs(TrainS - Before) / DeltaSeconds : Speed;
}

void FWbMaglev::Place()
{
	const double Wait = (Period - Out.Duration - Back.Duration) * 0.5;
	double C = CycleTime;
	if (C < Out.Duration) { TrainS = TripDistance(Out, C); bOutward = true; }
	else if (C < Out.Duration + Wait) { TrainS = Length; bOutward = true; }
	else if (C < Out.Duration + Wait + Back.Duration) { TrainS = Length - TripDistance(Back, C - Out.Duration - Wait); bOutward = false; }
	else { TrainS = 0.0; bOutward = false; }

	for (FBatch& B : Batches)
	{
		if (B.Before.Num() == B.Now.Num()) { Swap(B.Before, B.Now); } else { B.Before = B.Now; }
	}
	TArray<int32, TInlineAllocator<8>> Count;
	Count.SetNumZeroed(Batches.Num());
	Cars.SetNum(CarDefs.Num());
	for (int32 i = 0; i < CarDefs.Num(); ++i)
	{
		const FCarDef& Def = CarDefs[i];
		const double S = TrainS + Def.Offset;
		FVector Mid, Front, Rear, Tn;
		At(S, Mid, Tn);
		At(S + Def.Length * 0.32, Front, Tn);
		At(S - Def.Length * 0.32, Rear, Tn);
		FWbMaglevCar& Car = Cars[i];
		const FVector Along = (Front - Rear).GetSafeNormal();
		Car.Position = (Front + Rear) * 0.5;
		Car.Position.Z = FMath::Max(Car.Position.Z, Mid.Z);      // over a crest the middle of a car rides on the beam, its ends do not sink into it
		Car.Forward = Def.bTurned ? -Along : Along;
		const FVector Right = FVector::CrossProduct(Along, FVector::UpVector).GetSafeNormal();
		Car.Up = FVector::CrossProduct(Right, Along).GetSafeNormal();
		Car.Mesh = Def.Mesh;
		Car.bTurned = Def.bTurned;
		FBatch& B = Batches[Def.Batch];
		FTransform Xf = FWbRailFrame::Facing(Car.Position + Car.Up * B.StandInLift, Car.Forward, Car.Up).ToUE();
		if (B.bStandIn) { Xf.SetScale3D(B.StandInScale); }
		const int32 Slot = Count[Def.Batch]++;
		if (B.Now.IsValidIndex(Slot)) { B.Now[Slot] = Xf; }
	}
	for (FBatch& B : Batches)
	{
		if (UInstancedStaticMeshComponent* Comp = B.Component.Get(); Comp && B.Now.Num() > 0)
		{
			const bool bHaveBefore = !bFirstPlace && B.Before.Num() == B.Now.Num();
			Comp->BatchUpdateInstancesTransforms(0, B.Now, bHaveBefore ? B.Before : B.Now, true, true, false);
		}
	}
	bFirstPlace = false;
}

bool FWbMaglev::GetCar(int32 Index, FWbMaglevCar& OutCar) const
{
	if (!Cars.IsValidIndex(Index)) { return false; }
	OutCar = Cars[Index];
	return true;
}

UInstancedStaticMeshComponent* FWbMaglev::Instances(AActor* Owner, FName Id, UStaticMesh* StandIn, bool bMovable, int32& OutStandIn)
{
	UStaticMesh* Mesh = FWbAssets::Get().Find(Id) ? FWbAssets::Get().LoadMesh(Id) : nullptr;
	OutStandIn = Mesh ? 0 : 1;
	if (!Mesh) { Mesh = StandIn; }
	if (!Mesh || !Owner) { return nullptr; }
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Owner);
	C->SetMobility(bMovable ? EComponentMobility::Movable : EComponentMobility::Static);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCanEverAffectNavigation(false);
	C->SetGenerateOverlapEvents(false);
	C->SetCastShadow(true);
	C->NumCustomDataFloats = WbWeather::NumFloats;
	if (!bMovable) { C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static; }
	else { C->SetHasPerInstancePrevTransforms(true); }      // the renderer gets last frame's place: motion vectors for the anti-aliasing
	C->SetupAttachment(Owner->GetRootComponent());
	C->RegisterComponent();
	ClearGlass(C);
	return C;
}

void FWbMaglev::Build(AActor* Owner, TFunctionRef<double(double, double)> Ground)
{
	if (Pos.Num() < 2 || !Owner) { return; }
	const FWbTune& T = FWbTune::Get();
	FWbAssets& Assets = FWbAssets::Get();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	const FName BeamId(TEXT("guideway_beam_16m")), Beam8Id(TEXT("guideway_beam_8m")), PylonId(TEXT("guideway_pylon")), FootId(TEXT("guideway_pylon_foot")), StationId(TEXT("guideway_station_a"));
	TArray<FString> StandIns;
	const auto Weathered = [&](FName Id, const FVector& MapPos, uint32 Seed, float* Custom)
	{
		const FWbAssetInfo* Info = Assets.Find(Id);
		const float Shade = 0.96f + 0.08f * U01(Mix(Seed, 7));
		WbWeather::Fill(Custom, U01(Mix(Seed, 3)), Shade, Info ? WbWeather::ForPlaced(*Info, MapPos) : FWbWeatherInstance());
	};

	// ---- where the joints are: the station's ends, and every 16 m outward from them
	const double BeamLength = 16.0;
	const double StationHalf = T.F(TEXT("maglev.station_length_m"), 96.0f) * 0.5;
	TArray<double> Joints;
	if (StationAt >= 0.0)
	{
		for (double S = StationAt - StationHalf; S > -BeamLength * 0.5; S -= BeamLength) { Joints.Insert(FMath::Max(S, 0.0), 0); }
		for (double S = StationAt + StationHalf; S < Length + BeamLength * 0.5; S += BeamLength) { Joints.Add(FMath::Min(S, Length)); }
	}
	else
	{
		for (double S = 0.0; S < Length + BeamLength * 0.5; S += BeamLength) { Joints.Add(FMath::Min(S, Length)); }
	}

	// ---- beams
	int32 StandIn = 0;
	UInstancedStaticMeshComponent* Beams = Instances(Owner, BeamId, Cube, false, StandIn);
	const bool bBeamStandIn = StandIn != 0;
	if (bBeamStandIn) { StandIns.Add(BeamId.ToString()); }
	int32 Short = 0;
	UInstancedStaticMeshComponent* Beams8 = Assets.Find(Beam8Id) ? Instances(Owner, Beam8Id, nullptr, false, Short) : nullptr;
	// In the station the beam without its walkway and trays (the station's own platforms are there).
	const FName BareId(TEXT("guideway_beam_16m_bare"));
	UInstancedStaticMeshComponent* BeamsBare = Assets.Find(BareId) ? Instances(Owner, BareId, nullptr, false, Short) : nullptr;
	const bool bBend = Beams && !bBeamStandIn && CanBend(Beams->GetStaticMesh()) && T.F(TEXT("maglev.bend"), 1.0f) > 0.5f;
	int32 NumBeams = 0;
	float Custom[WbWeather::NumFloats];
	for (int32 i = 0; i + 1 < Joints.Num(); ++i)
	{
		const double A = Joints[i], B = Joints[i + 1], L = B - A;
		if (L < 0.5) { continue; }
		const bool bInStation = StationAt >= 0.0 && A >= StationAt - StationHalf - 0.01 && B <= StationAt + StationHalf + 0.01;
		if (bInStation && T.F(TEXT("maglev.station_has_beams"), 0.0f) > 0.5f) { continue; }   // a station that brings its own
		FVector P0, T0, P1, T1, Pm, Tm;
		At(A, P0, T0);
		At(B, P1, T1);
		At((A + B) * 0.5, Pm, Tm);
		UInstancedStaticMeshComponent* Use = (Beams8 && L < 11.0) ? Beams8 : (bInStation && BeamsBare) ? BeamsBare : Beams;
		const double Unit = Use == Beams8 ? 8.0 : BeamLength;
		if (!Use) { continue; }
		Weathered(Use == Beams8 ? Beam8Id : Use == BeamsBare ? BareId : BeamId, Pm, Mix(1905, uint32(i)), Custom);
		FTransform Xf;
		if (bBend)
		{
			// One arc through the middle of the span, as the railway bends a track panel (custom data 2..6).
			const double Kh = FMath::FindDeltaAngleRadians(FMath::Atan2(T0.Y, T0.X), FMath::Atan2(T1.Y, T1.X)) / L;
			const double Kv = (FMath::Asin(FMath::Clamp(T1.Z, -1.0, 1.0)) - FMath::Asin(FMath::Clamp(T0.Z, -1.0, 1.0))) / L;
			Xf = FWbRailFrame::Along(Pm, Tm, FVector::UpVector).ToUE();
			Custom[2] = float(Kh); Custom[3] = float(Kv); Custom[4] = 0.0f; Custom[5] = 0.0f; Custom[6] = float(L / Unit);
		}
		else
		{
			// A straight beam from joint to joint: at 400 m radius the line leaves its middle by 8 cm.
			const FVector Chord = P1 - P0;
			Xf = FWbRailFrame::Along((P0 + P1) * 0.5 - FVector(0, 0, bBeamStandIn ? 0.8 : 0.0), Chord.GetSafeNormal(), FVector::UpVector).ToUE();
			Xf.SetScale3D(bBeamStandIn ? FVector(2.8, Chord.Size(), 1.6) : FVector(1.0, Chord.Size() / Unit, 1.0));
		}
		AddOne(Use, Xf, Custom);
		++NumBeams;
	}

	// ---- pylons: one under every joint, upright, its foot on the ground
	UInstancedStaticMeshComponent* Pylons = Instances(Owner, PylonId, Cylinder, false, StandIn);
	const bool bPylonStandIn = StandIn != 0;
	if (bPylonStandIn) { StandIns.Add(PylonId.ToString()); }
	int32 FootStandIn = 0;
	UInstancedStaticMeshComponent* Feet = Assets.Find(FootId) ? Instances(Owner, FootId, nullptr, false, FootStandIn) : nullptr;
	// Fifteen years of use: ivy up one pylon in four, a tag on a foot now and then (the track artist's variants).
	const FName IvyId(TEXT("guideway_pylon_ivy")), TagId(TEXT("guideway_pylon_foot_tag"));
	UInstancedStaticMeshComponent* Ivy = Assets.Find(IvyId) ? Instances(Owner, IvyId, nullptr, false, FootStandIn) : nullptr;
	UInstancedStaticMeshComponent* Tagged = Assets.Find(TagId) ? Instances(Owner, TagId, nullptr, false, FootStandIn) : nullptr;
	const float IvyShare = T.F(TEXT("maglev.ivy_share"), 0.25f), TagShare = T.F(TEXT("maglev.tag_share"), 0.12f);
	int32 NumPylons = 0;
	double TallestPylon = 0.0;
	for (int32 i = 0; i < Joints.Num(); ++i)
	{
		const double S = Joints[i];
		if (StationAt >= 0.0 && FMath::Abs(S - StationAt) < StationHalf - 0.5 && T.F(TEXT("maglev.station_has_pylons"), 0.0f) > 0.5f) { continue; }
		FVector P, Tn;
		At(S, P, Tn);
		const double G = Ground(P.X, P.Y);
		const double Tall = P.Z - G;
		TallestPylon = FMath::Max(TallestPylon, Tall);
		const FVector Flat = FVector(Tn.X, Tn.Y, 0.0).GetSafeNormal();
		Weathered(PylonId, P, Mix(2050, uint32(i)), Custom);
		if (Pylons)
		{
			FTransform Xf;
			if (bPylonStandIn)
			{
				const double Shaft = FMath::Max(Tall - 1.6, 1.0);
				Xf = FWbRailFrame::Along(P - FVector(0, 0, 1.6 + Shaft * 0.5), Flat, FVector::UpVector).ToUE();
				Xf.SetScale3D(FVector(1.5, 1.5, Shaft));
			}
			else { Xf = FWbRailFrame::Along(P, Flat, FVector::UpVector).ToUE(); }
			AddOne(Pylons, Xf, Custom);
		}
		const bool bInStation = StationAt >= 0.0 && FMath::Abs(S - StationAt) < StationHalf + 1.0;
		const float Roll = U01(Mix(2052, uint32(i)));
		UInstancedStaticMeshComponent* Foot = (Tagged && !bInStation && Roll < TagShare) ? Tagged : Feet;
		if (Foot)
		{
			Weathered(Foot == Tagged ? TagId : FootId, FVector(P.X, P.Y, G), Mix(2051, uint32(i)), Custom);
			AddOne(Foot, FWbRailFrame::Along(FVector(P.X, P.Y, G), Flat, FVector::UpVector).ToUE(), Custom);
		}
		if (Ivy && !bInStation && U01(Mix(2053, uint32(i))) < IvyShare)
		{
			Weathered(IvyId, FVector(P.X, P.Y, G), Mix(2054, uint32(i)), Custom);
			AddOne(Ivy, FWbRailFrame::Along(FVector(P.X, P.Y, G), Flat, FVector::UpVector).ToUE(), Custom);
		}
		++NumPylons;
	}

	// ---- the station, straight on its line
	if (StationAt >= 0.0)
	{
		FVector P, Tn;
		At(StationAt, P, Tn);
		const FVector Flat = FVector(Tn.X, Tn.Y, 0.0).GetSafeNormal();
		if (UInstancedStaticMeshComponent* Station = Instances(Owner, StationId, Cube, false, StandIn))
		{
			Weathered(StationId, P, 96, Custom);
			if (StandIn)
			{
				StandIns.Add(StationId.ToString());
				FTransform Deck = FWbRailFrame::Along(P - FVector(0, 0, 0.9), Flat, FVector::UpVector).ToUE();
				Deck.SetScale3D(FVector(13.0, 96.0, 1.8));
				AddOne(Station, Deck, Custom);
				FTransform Hall = FWbRailFrame::Along(FVector(P.X, P.Y, Ground(P.X, P.Y) + 2.2), Flat, FVector::UpVector).ToUE();
				Hall.SetScale3D(FVector(16.0, 40.0, 4.4));
				AddOne(Station, Hall, Custom);
			}
			else
			{
				// The art's track runs along its Y; a station built across (its long side along X) is turned to the line.
				const FWbAssetInfo* Info = Assets.Find(StationId);
				// The art's line runs along its Y, its forecourt at -Y; it is symmetric across the line (a stair, a lift and a
				// pavilion each side), so its west side faces the town whichever way it turns. maglev.station_front = 1 puts
				// the forecourt the way the route's points run (on Marlvale 2050: south, where the land is 5 m higher and
				// would bury the pavilions), -1 (the default) the other way, toward the river, where the land is lowest.
				const FVector Size = Info ? Info->BoundsM.GetSize() : FVector(1, 2, 1);
				const double Turn = FMath::DegreesToRadians(double(T.F(TEXT("maglev.station_turn_deg"), Size.X > Size.Y * 1.2 ? 90.0f : 0.0f)));
				const FVector Dir = Flat * FMath::Cos(Turn) + FVector(-Flat.Y, Flat.X, 0.0) * FMath::Sin(Turn);
				const bool bFrontDown = T.F(TEXT("maglev.station_front"), -1.0f) > 0.0f;
				AddOne(Station, (bFrontDown ? FWbRailFrame::Facing(P, Dir, FVector::UpVector) : FWbRailFrame::Along(P, Dir, FVector::UpVector)).ToUE(), Custom);
				// Where the land lies under it (the art expects it 9 m down everywhere).
				FVector E0, E1, Tn0;
				At(StationAt - StationHalf, E0, Tn0);
				At(StationAt + StationHalf, E1, Tn0);
				UE_LOG(LogWb, Display, TEXT("LogWb: maglev: station at %.0f, %.0f, running surface %.1f; land under its ends %.1f and %.1f, under its middle %.1f; forecourt %s"),
					P.X, P.Y, P.Z, Ground(E0.X, E0.Y), Ground(E1.X, E1.Y), Ground(P.X, P.Y), bFrontDown ? TEXT("down the line") : TEXT("up the line"));
			}
			Station->MarkRenderStateDirty();
		}
	}
	for (UInstancedStaticMeshComponent* C : { Beams, Beams8, BeamsBare, Pylons, Feet, Ivy, Tagged }) { if (C) { C->MarkRenderStateDirty(); } }

	// ---- the train: lead car, middle cars, and the lead car again at the tail (turned, unless the art has a rear car)
	const int32 Middle = FMath::Clamp(FMath::RoundToInt32(T.F(TEXT("maglev.middle_cars"), 1.0f)), 0, 6);
	const FName LeadId(TEXT("maglev_car_a")), MidId(TEXT("maglev_car_b")), RearId(TEXT("maglev_car_a_rear"));
	const bool bRear = Assets.Find(RearId) != nullptr;
	TArray<TPair<FName, bool>> Consist;
	Consist.Emplace(LeadId, false);
	for (int32 i = 0; i < Middle; ++i) { Consist.Emplace(MidId, false); }
	Consist.Emplace(bRear ? RearId : LeadId, !bRear);
	TMap<FName, int32> BatchOf;
	CarDefs.Reset();
	Batches.Reset();
	TrainLength = 0.0;
	for (const TPair<FName, bool>& Car : Consist)
	{
		FCarDef Def;
		Def.Mesh = Car.Key;
		Def.bTurned = Car.Value;
		const FWbAssetInfo* Info = Assets.Find(Car.Key);
		Def.Length = Info && Info->BoundsM.IsValid ? FMath::Max(Info->BoundsM.GetSize().Y, 8.0) : 25.0;
		if (Info && Info->Sidecar.IsValid())
		{
			double Stated = 0.0;
			if (Info->Sidecar->TryGetNumberField(TEXT("length"), Stated) && Stated > 4.0) { Def.Length = Stated; }      // between coupling planes
		}
		if (int32* Found = BatchOf.Find(Car.Key)) { Def.Batch = *Found; }
		else
		{
			int32 CarStandIn = 0;
			FBatch B;
			B.Component = Instances(Owner, Car.Key, Cube, true, CarStandIn);
			B.bStandIn = CarStandIn != 0;
			if (B.bStandIn) { StandIns.AddUnique(Car.Key.ToString()); B.StandInScale = FVector(3.1, 24.6, 3.5); B.StandInLift = 2.0; }
			Def.Batch = Batches.Add(B);
			BatchOf.Add(Car.Key, Def.Batch);
		}
		CarDefs.Add(Def);
		TrainLength += Def.Length;
	}
	// The lead car is ahead on the outward trip: offsets run from the front of the train back.
	double Back0 = TrainLength * 0.5;
	for (int32 i = 0; i < CarDefs.Num(); ++i)
	{
		FCarDef& Def = CarDefs[i];
		Def.Offset = Back0 - Def.Length * 0.5;
		Back0 -= Def.Length;
		FBatch& B = Batches[Def.Batch];
		B.Now.Add(FTransform::Identity);
		if (UInstancedStaticMeshComponent* C = B.Component.Get())
		{
			const FWbAssetInfo* Info = Assets.Find(Def.Mesh);
			WbWeather::Fill(Custom, U01(Mix(77, uint32(i))), 1.0f, Info ? WbWeather::ForVehicle(*Info, 2050u + uint32(i)) : FWbWeatherInstance());
			AddOne(C, FTransform::Identity, Custom);
		}
	}
	bBuilt = true;
	bFirstPlace = true;
	Place();
	UE_LOG(LogWb, Display, TEXT("LogWb: maglev: guideway built: %d beams (%s), %d pylons (tallest %.1f m), train of %d cars, %.0f m; stand-ins: %s"),
		NumBeams, bBend ? TEXT("bent to the line") : TEXT("straight from joint to joint"), NumPylons, TallestPylon, CarDefs.Num(), TrainLength,
		StandIns.Num() ? *FString::Join(StandIns, TEXT(", ")) : TEXT("none"));
	UE_LOG(LogWb, Display, TEXT("LogWb: maglev: %s"), *Describe());
}

FString FWbMaglev::Describe() const
{
	// The timetable in film terms: mt is seconds after the train leaves the station on its outward trip.
	FString S = FString::Printf(TEXT("timetable: outward trip %.0f s (stops %.0f to %.0f), back %.0f s (stops %.0f to %.0f), a round every %.0f s. Outward, the middle of the train is at"),
		Out.Duration, Out.Arrive, Out.Depart, Back.Duration, Back.Arrive, Back.Depart, Period);
	for (double Mt = -60.0; Mt <= 60.01; Mt += 10.0)
	{
		const double D = TripDistance(Out, Mt + Out.Depart);
		FVector P, Tn;
		At(D, P, Tn);
		const int32 I = FMath::Clamp(FMath::RoundToInt32(D / kStep), 0, Out.Vel.Num() - 1);
		S += FString::Printf(TEXT(" mt%+.0f: %.0f,%.0f (%.0f km/h);"), Mt, P.X, P.Y, Out.Vel.Num() ? Out.Vel[I] * 3.6 : 0.0);
	}
	return S;
}
