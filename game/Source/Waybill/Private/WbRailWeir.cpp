#include "WbRailWeir.h"

#include "WbAssets.h"
#include "WbMeshBuild.h"
#include "WbTerrain.h"
#include "WbTune.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	/** One point of the falling sheet's section: metres downstream of the crest line, metres relative to the upper water, how white. */
	struct FSection
	{
		double D = 0.0, Z = 0.0;
		float White = 0.0f;   // on the fall: how far it has broken white. On the skirt: 1 at the fall, 0 at its outer edge
		float Boil = 0.0f;    // 0 on the fall, 1 on the skirt that boils at its foot
	};
}

FWbWeirPiece FWbWeirPiece::Of(FName Asset)
{
	FWbWeirPiece P;
	const FWbAssetInfo* Info = FWbAssets::Get().Find(Asset);
	const TSharedPtr<FJsonObject>* Water = nullptr;
	if (!Info || !Info->Sidecar.IsValid() || !Info->Sidecar->TryGetObjectField(TEXT("water"), Water)) { return P; }
	P.bValid = true;
	(*Water)->TryGetNumberField(TEXT("upper_z"), P.Upper);
	(*Water)->TryGetNumberField(TEXT("lower_z"), P.Lower);
	(*Water)->TryGetNumberField(TEXT("apron_end_y"), P.ApronEndY);
	const TArray<TSharedPtr<FJsonValue>>* Crest = nullptr;
	if ((*Water)->TryGetArrayField(TEXT("crest_y"), Crest) && Crest->Num() == 2)
	{
		P.CrestLip = FMath::Min((*Crest)[0]->AsNumber(), (*Crest)[1]->AsNumber());
		P.CrestBack = FMath::Max((*Crest)[0]->AsNumber(), (*Crest)[1]->AsNumber());
	}
	// The lip the water leaves the sill at, and where the fall meets the lower water: the block's "lip_y" and
	// "toe_y", or the anchor "foot".
	(*Water)->TryGetNumberField(TEXT("lip_y"), P.CrestLip);
	if (const FVector* Foot = Info->Anchors.Find(TEXT("foot"))) { P.FootY = Foot->Y; }
	P.ToeZ = P.Lower;
	if ((*Water)->TryGetNumberField(TEXT("toe_y"), P.FootY))
	{
		// A glacis. The contract's numbers for weir_a (its sill 5 cm under the pool, the slope starting a step
		// lower, the toe 0.28 m under the lower water, a dish of 5.5 cm), unless the block gives its own.
		P.bGlacis = true;
		P.LipZ = P.Upper - 0.14;
		P.ToeZ = P.Lower - 0.28;
		P.Dish = 0.055;
		(*Water)->TryGetNumberField(TEXT("lip_z"), P.LipZ);
		(*Water)->TryGetNumberField(TEXT("toe_z"), P.ToeZ);
		(*Water)->TryGetNumberField(TEXT("dish_m"), P.Dish);
	}
	P.FootY = FMath::Min(P.FootY, P.CrestLip - 0.3);
	// An end piece: the water stops at its wing wall, or sooner at a sluice; the bed is lowered as far as the wall's back.
	// (The block may say so itself with "run_x": [a, b]; until it does, the numbers of weir_end_a.)
	FString Bank;
	bool bSluice = false;
	Info->Sidecar->TryGetStringField(TEXT("bank"), Bank);
	Info->Sidecar->TryGetBoolField(TEXT("sluice"), bSluice);
	if (Bank == TEXT("+X")) { P.RunB = bSluice ? -0.65 : 1.15; P.BodyB = 2.1; }
	else if (Bank == TEXT("-X")) { P.RunA = bSluice ? 0.65 : -1.15; P.BodyA = -2.1; }
	const TArray<TSharedPtr<FJsonValue>>* Run = nullptr;
	if ((*Water)->TryGetArrayField(TEXT("run_x"), Run) && Run->Num() == 2)
	{
		P.RunA = FMath::Min((*Run)[0]->AsNumber(), (*Run)[1]->AsNumber());
		P.RunB = FMath::Max((*Run)[0]->AsNumber(), (*Run)[1]->AsNumber());
	}
	return P;
}

void FWbWeirWater::Build(AActor* Owner, const TArray<FPlaced>& Pieces)
{
	if (UStaticMeshComponent* Old = Sheet.Get()) { Old->DestroyComponent(); }
	Sheet = nullptr;
	Runs.Reset();
	if (!Owner) { return; }

	// ---- The stretches of crest the water runs over, joined end to end into runs.
	for (const FPlaced& Placed : Pieces)
	{
		const FWbWeirPiece Piece = FWbWeirPiece::Of(Placed.Asset);
		if (!Piece.bValid || Piece.RunB - Piece.RunA < 0.2) { continue; }
		FRun Run;
		Run.Down = -Placed.Frame.Y;
		Run.A = Placed.Frame.Point(FVector(Piece.RunA, 0, Piece.Upper));
		Run.B = Placed.Frame.Point(FVector(Piece.RunB, 0, Piece.Upper));
		Run.Upper = Placed.Frame.O.Z + Piece.Upper;
		Run.Lower = Placed.Frame.O.Z + Piece.Lower;
		Run.Lip = -Piece.CrestLip;
		Run.Back = -Piece.CrestBack - 0.20;   // a hand's width behind the sill, so all of it lies under the darkening film
		Run.Toe = -Piece.FootY;
		Run.Foot = Run.Toe;
		Run.bGlacis = Piece.bGlacis;
		Run.LipZ = Piece.LipZ - Piece.Upper;
		Run.ToeZ = Piece.ToeZ - Piece.Upper;
		Run.Dish = Piece.Dish;
		if (Run.bGlacis)
		{
			// Where the slope goes under the lower water: the fall ends there, and the boil begins.
			for (int32 k = 0; k <= 200; ++k)
			{
				const double T = k / 200.0;
				const double Stone = Run.LipZ + (Run.ToeZ - Run.LipZ) * FMath::Pow(T, 0.92) - Run.Dish * FMath::Sin(UE_DOUBLE_PI * T);
				if (Stone <= Piece.Lower - Piece.Upper - 0.02) { Run.Foot = FMath::Lerp(Run.Lip, Run.Toe, T); break; }
			}
		}
		// The river's upper surface ends on the tile line where its level steps (AWbTerrain::BuildWater): the
		// sheet takes over exactly there. The crest stands on that line, give or take a hand's width.
		const double Along = FVector::DotProduct(Placed.Frame.O, Run.Down);
		Run.Start = FMath::Clamp(FMath::RoundToDouble(Along / 8.0) * 8.0 - Along, -Piece.CrestBack + 0.05, Run.Lip - 0.1);
		bool bJoined = false;
		for (FRun& Other : Runs)
		{
			if (FVector::DotProduct(Other.Down, Run.Down) < 0.999 || FMath::Abs(Other.Upper - Run.Upper) > 0.02 || FMath::Abs(Other.Start - Run.Start) > 0.02) { continue; }
			if (FVector::Dist(Other.B, Run.A) < 0.3) { Other.B = Run.B; bJoined = true; break; }
			if (FVector::Dist(Other.A, Run.B) < 0.3) { Other.A = Run.A; bJoined = true; break; }
		}
		if (!bJoined) { Runs.Add(Run); }
	}
	// Pieces come in any order: join the runs that now meet.
	for (int32 i = 0; i < Runs.Num(); ++i)
	{
		for (int32 j = Runs.Num() - 1; j > i; --j)
		{
			if (FVector::DotProduct(Runs[i].Down, Runs[j].Down) < 0.999 || FMath::Abs(Runs[i].Upper - Runs[j].Upper) > 0.02) { continue; }
			if (FVector::Dist(Runs[i].B, Runs[j].A) < 0.3) { Runs[i].B = Runs[j].B; Runs.RemoveAt(j); j = Runs.Num(); }
			else if (FVector::Dist(Runs[i].A, Runs[j].B) < 0.3) { Runs[i].A = Runs[j].A; Runs.RemoveAt(j); j = Runs.Num(); }
		}
	}
	if (Runs.Num() == 0) { return; }

	// ---- The sheet: one mesh for all runs. Along the crest a column every half metre; down the fall the section below.
	TArray<FWbMeshVertex> Vertices;
	TArray<uint32> Indices;
	const FWbTune& Tune = FWbTune::Get();
	const double Film = Tune.F(TEXT("weir.film_m"), 0.10f);         // how far the sheet stands off the face
	const double SillDepth = Tune.F(TEXT("weir.sill_m"), 0.05f);    // the sill's top under the upper water
	for (const FRun& Run : Runs)
	{
		const double Drop = Run.Upper - Run.Lower;
		// Over the crest stones (3 cm under the upper water) the pool's surface runs on level, dips as it gathers
		// speed and rounds over the lip; then it slides down the face, a film over the stones, to the lower water
		// and a little under it, so the river's own surface cuts it off.
		// It begins at the back of the crest stones, a finger above the pool's own surface (which is hidden under
		// it from there on): thin clear water over pale stone cannot be seen, and the sheet's water is made to
		// darken what lies under it, as wet stone is dark.
		TArray<FSection> Section;
		Section.Add({ Run.Back, 0.010, 0.0f, 0.0f });
		Section.Add({ FMath::Lerp(Run.Back, Run.Lip, 0.55), 0.008, 0.0f, 0.0f });
		Section.Add({ Run.Lip - 0.22, 0.002, 0.0f, 0.0f });
		Section.Add({ Run.Lip - 0.06, -0.008, 0.0f, 0.0f });
		const double FaceRun = FMath::Max(Run.Toe - Run.Lip, 0.3);
		const double Wetted = FMath::Max(Run.Foot - Run.Lip, 0.3);     // the part of the face above the lower water
		const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Wetted / 0.2), 4, 48);
		for (int32 k = 0; k <= Steps; ++k)
		{
			const double Down = double(k) / Steps;              // 0 at the lip, 1 where the face goes under the lower water
			const double D = Run.Lip + Wetted * Down;
			const double T = (D - Run.Lip) / FaceRun;           // along the whole face, to its toe
			// The stone under it. A glacis: from a step below the sill, dished, to its toe under the lower water.
			// Otherwise a straight fall from the sill's edge to the lower water (over steps it skims their noses).
			const double Stone = Run.bGlacis ? Run.LipZ + (Run.ToeZ - Run.LipZ) * FMath::Pow(T, 0.92) - Run.Dish * FMath::Sin(UE_DOUBLE_PI * T) : FMath::Lerp(-SillDepth, -Drop, T);
			// Off the stone by the film: enough to clear every sett (they stand up to 6 cm proud of the slope's own
			// line, in courses: a thinner sheet let them through as a regular hatch). At the lip it is still the
			// pool's surface rounding over.
			double Z = Stone + Film;
			if (Down < 0.14) { Z = FMath::Lerp(FMath::Max(Z, -0.012), Z, Down / 0.14); }
			Section.Add({ D, FMath::Max(Z, -Drop + 0.07), float(FMath::SmoothStep(0.03, 0.62, Down)), 0.0f });
		}
		// Where the fall meets the lower water it does not slide under a flat surface along a ruled line: it piles
		// up and boils. A skirt lies on over the river's surface for a few metres, a hand above it at the fall and
		// sinking under it further out; the material heaves it, so where it goes under is never a straight line.
		const double Skirt = Tune.F(TEXT("weir.boil_m"), 2.6f);
		const int32 SkirtRows = 11;
		for (int32 j = 1; j <= SkirtRows; ++j)
		{
			const double U = double(j) / SkirtRows;
			Section.Add({ Run.Foot + Skirt * U, -Drop + FMath::Lerp(0.07, -0.08, FMath::Pow(U, 0.8)), float(1.0 - FMath::Pow(U, 1.4)), float(FMath::Min(U * 5.0, 1.0)) });
		}

		const FVector Crest = (Run.B - Run.A).GetSafeNormal();
		const double Length = FVector::Dist(Run.A, Run.B);
		const int32 Columns = FMath::Max(FMath::CeilToInt32(Length / 0.25), 1);
		const uint32 Base = uint32(Vertices.Num());
		const int32 Rows = Section.Num();
		for (int32 c = 0; c <= Columns; ++c)
		{
			const double U = Length * c / Columns;
			double Path = 0.0;
			for (int32 r = 0; r < Rows; ++r)
			{
				const FSection& S = Section[r];
				if (r > 0) { Path += FVector2D(S.D - Section[r - 1].D, S.Z - Section[r - 1].Z).Size(); }
				// The normal of the section, in the plane of the fall.
				const FSection& Before = Section[FMath::Max(r - 1, 0)];
				const FSection& After = Section[FMath::Min(r + 1, Rows - 1)];
				const FVector2D Tangent = FVector2D(After.D - Before.D, After.Z - Before.Z).GetSafeNormal();
				const FVector Normal = (Run.Down * -Tangent.Y + FVector(0, 0, 1) * Tangent.X).GetSafeNormal();
				const FVector P = Run.A + Crest * U + Run.Down * S.D + FVector(0, 0, S.Z);
				FWbMeshVertex V;
				V.Position = FVector3f(Wb::ToUE(P));
				V.Normal = FVector3f(float(Normal.X), float(-Normal.Y), float(Normal.Z));
				V.UV = FVector2f(float(U), float(Path));
				// Numbers for the material, as bytes (the material reads them back as they are): r white, g the boiling skirt, b how far down the fall.
				const auto Byte = [](double X) { return uint8(FMath::Clamp(FMath::RoundToInt32(X * 255.0), 0, 255)); };
				V.Color = FColor(Byte(S.White), Byte(S.Boil), Byte((S.D - Run.Lip) / FMath::Max(Run.Foot - Run.Lip, 0.1)), 255);
				Vertices.Add(V);
			}
		}
		// Winding for a face that looks up and downstream, whichever way the crest runs: as the river's own surface
		// is wound (AWbTerrain::BuildWater), first edge x second edge points down in Unreal's axes.
		const bool bFlip = FVector::DotProduct(FVector::CrossProduct(Wb::ToUE(Crest), Wb::ToUE(Run.Down)), FVector(0, 0, 1)) > 0.0;
		for (int32 c = 0; c < Columns; ++c)
		{
			for (int32 r = 0; r + 1 < Rows; ++r)
			{
				const uint32 A = Base + c * Rows + r, B = A + Rows, C = A + 1, D = B + 1;
				if (bFlip) { Indices.Append({ A, C, B, B, C, D }); }
				else { Indices.Append({ A, B, C, B, D, C }); }
			}
		}
	}

	UMaterialInterface* Water = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_Water.M_Water"));
	if (!Water || Indices.Num() == 0) { return; }
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Water, Owner);
	// A film a few centimetres deep: at the river's own clarity the stones under it would look dry.
	FLinearColor Absorption(0.0240f, 0.0170f, 0.0420f, 1.0f);
	Material->GetVectorParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Absorption"))), Absorption);
	const float Wet = Tune.F(TEXT("weir.wet"), 9.0f);
	Material->SetVectorParameterValue(TEXT("Absorption"), FLinearColor(Absorption.R * Wet, Absorption.G * Wet, Absorption.B * Wet, 1.0f));
	SheetMaterial = Material;
	UStaticMesh* Mesh = WbMesh::Build(Owner, Vertices, Indices, Material, false, false);
	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(Owner);
	Component->SetMobility(EComponentMobility::Static);
	Component->SetStaticMesh(Mesh);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCastShadow(false);
	Component->bAffectDynamicIndirectLighting = false;
	Component->bAffectDistanceFieldLighting = false;
	Component->bVisibleInRayTracing = false;
	Component->SetupAttachment(Owner->GetRootComponent());
	Component->RegisterComponent();
	Sheet = Component;
	double Total = 0.0;
	for (const FRun& Run : Runs) { Total += FVector::Dist(Run.A, Run.B); }
	UE_LOG(LogWb, Display, TEXT("LogWb: weir: %d run(s) of falling water, %.1f m of crest in all, %d triangles; the first falls %.2f m over %.2f m toward (%.0f, %.0f), from (%.1f, %.1f) to (%.1f, %.1f)"),
		Runs.Num(), Total, Indices.Num() / 3, Runs[0].Upper - Runs[0].Lower, Runs[0].Foot - Runs[0].Lip, Runs[0].Down.X, Runs[0].Down.Y, Runs[0].A.X, Runs[0].A.Y, Runs[0].B.X, Runs[0].B.Y);
}

void FWbWeirWater::ApplyTo(UMaterialInstanceDynamic* Material, double GameSeconds, bool bSheet) const
{
	if (!Material) { return; }
	Material->SetScalarParameterValue(TEXT("WeirTime"), float(FMath::Fmod(GameSeconds, 3600.0)));
	Material->SetScalarParameterValue(TEXT("Sheet"), bSheet ? 1.0f : 0.0f);
	// The river's material knows one weir (the longest): where its crest is, which way it falls and how far.
	const FRun* Best = nullptr;
	for (const FRun& Run : Runs) { if (!Best || FVector::DistSquared(Run.A, Run.B) > FVector::DistSquared(Best->A, Best->B)) { Best = &Run; } }
	if (!Best)
	{
		Material->SetVectorParameterValue(TEXT("WeirC"), FLinearColor(1, 0, 0, 0));
		return;
	}
	Material->SetVectorParameterValue(TEXT("WeirA"), FLinearColor(float(Best->A.X), float(Best->A.Y), float(Best->Upper), 0.0f));
	Material->SetVectorParameterValue(TEXT("WeirB"), FLinearColor(float(Best->B.X), float(Best->B.Y), float(Best->Lower), 0.0f));
	Material->SetVectorParameterValue(TEXT("WeirC"), FLinearColor(float(Best->Down.X), float(Best->Down.Y), float(Best->Lip), float(Best->Foot)));
}

void FWbWeirWater::Update(const UObject* WorldContext, double GameSeconds)
{
	if (Runs.Num() == 0) { return; }
	ApplyTo(SheetMaterial.Get(), GameSeconds, true);
	// The terrain makes a new water material whenever it rebuilds its water: ask for it every frame.
	if (const AWbTerrain* Terrain = AWbTerrain::Get(WorldContext)) { ApplyTo(Terrain->GetWaterMaterial(), GameSeconds, false); }
}
