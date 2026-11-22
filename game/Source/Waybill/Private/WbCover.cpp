#include "WbCover.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbSettings.h"
#include "WbTune.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

namespace
{
	uint32 Hash(uint32 X) { X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16; return X; }
	double Rand01(uint32 R) { return (R & 0xFFFFFFu) / double(0x1000000); }

	/** Smooth value noise over the tile grid, 0..1 (drawing only: where the long grass and the flowers grow). */
	double VNoise(double X, double Y, uint32 Salt)
	{
		const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::FloorToInt32(Y);
		double U = X - X0, V = Y - Y0;
		U = U * U * (3.0 - 2.0 * U);
		V = V * V * (3.0 - 2.0 * V);
		auto C = [&](int32 Cx, int32 Cy) { return Rand01(Hash(uint32(Cx) * 73856093u ^ uint32(Cy) * 19349663u ^ Salt * 83492791u)); };
		return FMath::Lerp(FMath::Lerp(C(X0, Y0), C(X0 + 1, Y0), U), FMath::Lerp(C(X0, Y0 + 1), C(X0 + 1, Y0 + 1), U), V);
	}

	// The meshes (art/blender/tiles/foliage.py). Trees: kind x 3 variants (a large, b middle, c small); then the cover.
	enum : int32
	{
		KOak = 0, KLime, KBirch, KPoplar, KHawthorn, KFruit, KSpruce, KPine, NumTreeKinds,
		MGrass = NumTreeKinds * 3, MFlowers = MGrass + 3, MFern = MFlowers + 3, MBush = MFern + 2, MSapling = MBush + 3,
		MReeds = MSapling + 3, MRushes = MReeds + 2, MLily = MRushes + 2, NumMeshes = MLily + 2
	};
	const TCHAR* const TreeKindNames[NumTreeKinds] = { TEXT("oak"), TEXT("lime"), TEXT("birch"), TEXT("poplar"), TEXT("hawthorn"), TEXT("fruit"), TEXT("spruce"), TEXT("pine") };
	// When the look-2 trees are not imported: the 1a tree drawn instead (large for a and b, small for c).
	const TCHAR* const TreeKinds1a[NumTreeKinds] = { TEXT("oak"), TEXT("lime"), TEXT("birch"), TEXT("lime"), TEXT("oak"), TEXT("oak"), TEXT("spruce"), TEXT("spruce") };

	FName MeshName(int32 M)
	{
		if (M < MGrass) { return FName(*FString::Printf(TEXT("tree2_%s_%c"), TreeKindNames[M / 3], TCHAR('a' + M % 3))); }
		struct FRange { int32 First, Count; const TCHAR* Name; };
		static const FRange Ranges[] = { { MGrass, 3, TEXT("cover_grass") }, { MFlowers, 3, TEXT("cover_flowers") }, { MFern, 2, TEXT("cover_fern") },
			{ MBush, 3, TEXT("cover_bush") }, { MSapling, 3, TEXT("cover_sapling") }, { MReeds, 2, TEXT("shore_reeds") }, { MRushes, 2, TEXT("shore_rushes") },
			{ MLily, 2, TEXT("shore_lily") } };
		for (const FRange& R : Ranges) { if (M >= R.First && M < R.First + R.Count) { return FName(*FString::Printf(TEXT("%s_%c"), R.Name, TCHAR('a' + M - R.First))); } }
		return NAME_None;
	}
	bool CastsShadow(int32 M) { return M < MGrass || (M >= MFern && M < MReeds); }
	bool Sinks(int32 M) { return M >= MGrass && M < MFern; }

	/** Which look-2 tree for the core's kind (0..2 broadleaf, 3 conifer) and a hash; lone trees may be fruit trees. */
	int32 TreeKindFor(int32 CoreKind, uint32 R, bool bLone)
	{
		const double U = Rand01(R);
		switch (CoreKind)
		{
		case 0: return bLone && U < 0.12 ? KFruit : U < 0.48 ? KOak : U < 0.70 ? KLime : U < 0.84 ? KHawthorn : KBirch;
		case 1: return bLone && U < 0.08 ? KFruit : U < 0.42 ? KLime : U < 0.66 ? KBirch : U < 0.84 ? KOak : KPoplar;
		case 2: return U < 0.46 ? KBirch : U < 0.66 ? KPoplar : U < 0.84 ? KOak : KLime;
		default: return U < 0.7 ? KSpruce : KPine;
		}
	}
}

AWbCover::AWbCover()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AWbCover::Init(UWbGame* InGame, AWbLand* InLand)
{
	Game = InGame;
	Land = InLand;
	Wind = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Tiles/Materials/MPC_Wind.MPC_Wind"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	ApplyWind();
	int32 Have = 0;
	for (int32 M = 0; M < NumMeshes; ++M) { Have += Game->Assets().HasArt(MeshName(M)) ? 1 : 0; }
	UE_LOG(LogWb, Display, TEXT("LogWb: cover: %d of %d look-2 plant meshes imported, wind collection %s"), Have, int32(NumMeshes), Wind ? TEXT("found") : TEXT("MISSING"));
}

void AWbCover::ApplyWind()
{
	const FWbTune& T = FWbTune::Get();
	TuneRevision = T.Revision;
	UWorld* World = GetWorld();
	if (!Wind || !World) { return; }
	UMaterialParameterCollectionInstance* I = World->GetParameterCollectionInstance(Wind);
	if (!I) { return; }
	const double Yaw = FMath::DegreesToRadians(T.F(TEXT("wind.dir"), 25.0f));
	I->SetVectorParameterValue(TEXT("Wind"), FLinearColor(float(FMath::Cos(Yaw)), float(FMath::Sin(Yaw)), T.F(TEXT("wind.speed"), 0.45f), T.F(TEXT("wind.gust"), 0.5f)));
	I->SetVectorParameterValue(TEXT("WindWave"), FLinearColor(T.F(TEXT("wind.gust_m"), 55.0f), T.F(TEXT("wind.gust_mps"), 9.0f), T.F(TEXT("wind.flutter"), 1.0f), 0.0f));
	I->SetVectorParameterValue(TEXT("Cover"), FLinearColor(T.F(TEXT("cover.fade_near_m"), 3000.0f) * 100.0f, T.F(TEXT("cover.fade_far_m"), 4500.0f) * 100.0f,
		T.F(TEXT("tree.wind_near_m"), 4500.0f) * 100.0f, T.F(TEXT("tree.wind_far_m"), 6000.0f) * 100.0f));
}

void AWbCover::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (FWbTune::Get().Revision != TuneRevision)
	{
		ApplyWind();
		ApplyPlantTints();
		for (int32 i = 0; i < TunedMids.Num(); ++i) { if (TunedMids[i]) { ApplyTuned(TunedMids[i], TunedPrefixes[i]); } }
	}
	// the Low preset drops the small plants first (grass, flowers, ferns, reeds, lilies); trees and bushes stay
	const int32 Preset = Game ? Game->Settings().Preset : 2;
	if (LastPreset >= 0 && (Preset == 0) != (LastPreset == 0) && W > 0) { RebuildAll(); }
	LastPreset = Preset;
}

float AWbCover::WoodAt(const UWbGame* InGame, int32 Px, int32 Py)
{
	const wbg::Core& Core = InGame->Core();
	const int32 Wd = Core.width(), Ht = Core.height();
	float Sum = 0.0f;
	for (int32 Ty = Py - 1; Ty <= Py; ++Ty)
	{
		for (int32 Tx = Px - 1; Tx <= Px; ++Tx)
		{
			if (Tx < 0 || Ty < 0 || Tx >= Wd || Ty >= Ht) { continue; }
			const wbg::Tile T = Core.tile(Tx, Ty);
			if (!T.water) { Sum += FMath::Clamp<int32>(T.trees - 1, 0, 3) / 3.0f; }      // a lone tree leaves the meadow as it is
		}
	}
	return Sum * 0.25f;
}

void AWbCover::OverridePlantMaterials(UInstancedStaticMeshComponent* Comp)
{
	const int32 N = Comp->GetNumMaterials();
	for (int32 i = 0; i < N; ++i)
	{
		UMaterialInterface* M = Comp->GetMaterial(i);
		if (!M || !M->GetName().StartsWith(TEXT("MI_fo2_"))) { continue; }
		TObjectPtr<UMaterialInstanceDynamic>& Mid = PlantMids.FindOrAdd(M);
		if (!Mid)
		{
			Mid = UMaterialInstanceDynamic::Create(M, this);
			FLinearColor Tint;
			if (M->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint)) { BaseTints.Add(M, Tint); }
			float Transmit = 0.0f;
			if (M->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("TransmitAmount")), Transmit)) { BaseTransmit.Add(M, Transmit); }
			ApplyPlantTint(M, Mid);
		}
		Comp->SetMaterial(i, Mid);
	}
}

void AWbCover::ApplyPlantTint(UMaterialInterface* Src, UMaterialInstanceDynamic* Mid)
{
	const FWbTune& T = FWbTune::Get();
	const FString Slot = Src->GetName().RightChop(3);                 // fo2_leaf_oak
	const bool bTree = Slot.StartsWith(TEXT("fo2_leaf")) || Slot.StartsWith(TEXT("fo2_needle"));
	const bool bLow = Slot == TEXT("fo2_grass") || Slot == TEXT("fo2_fern") || Slot == TEXT("fo2_reed") || Slot == TEXT("fo2_lily");
	if (const FLinearColor* Base = BaseTints.Find(Src))
	{
		const FLinearColor G = bTree ? T.C(TEXT("plant.grade"), FLinearColor::White) : bLow ? T.C(TEXT("plant.grade_grass"), FLinearColor::White) : FLinearColor::White;
		Mid->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Base->R * G.R, Base->G * G.G, Base->B * G.B, 1.0f));
	}
	// plant.transmit: how much light comes through every leaf and needle (1 = as made); less keeps the crowns' depth
	if (const float* Tr = BaseTransmit.Find(Src); Tr && bTree) { Mid->SetScalarParameterValue(TEXT("TransmitAmount"), *Tr * T.F(TEXT("plant.transmit"), 1.0f)); }
	ApplyTuned(Mid, FString(TEXT("plant.")) + Slot + TEXT("."));
}

void AWbCover::ApplyPlantTints()
{
	for (const auto& P : PlantMids) { if (P.Key && P.Value) { ApplyPlantTint(P.Key, P.Value); } }
}

UMaterialInterface* AWbCover::Tuned(UMaterialInterface* Base, const FString& Prefix)
{
	if (!Base) { return nullptr; }
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this);
	TunedMids.Add(Mid);
	TunedPrefixes.Add(Prefix);
	ApplyTuned(Mid, Prefix);
	return Mid;
}

void AWbCover::ApplyTuned(UMaterialInstanceDynamic* Mid, const FString& Prefix)
{
	const FWbTune& T = FWbTune::Get();
	TArray<FMaterialParameterInfo> Infos;
	TArray<FGuid> Ids;
	Mid->GetAllVectorParameterInfo(Infos, Ids);
	for (const FMaterialParameterInfo& I : Infos)
	{
		const FString Key = Prefix + I.Name.ToString();
		if (T.Has(*Key)) { Mid->SetVectorParameterValue(I.Name, T.C(*Key, FLinearColor::White)); }
	}
	Infos.Reset();
	Ids.Reset();
	Mid->GetAllScalarParameterInfo(Infos, Ids);
	for (const FMaterialParameterInfo& I : Infos)
	{
		const FString Key = Prefix + I.Name.ToString();
		if (T.Has(*Key)) { Mid->SetScalarParameterValue(I.Name, T.F(*Key, 0.0f)); }
	}
}

void AWbCover::RebuildAll()
{
	for (UInstancedStaticMeshComponent* C : Comps) { if (C) { C->DestroyComponent(); } }
	Comps.Reset();
	W = Game->Core().width();
	H = Game->Core().height();
	BlocksX = (W + Block - 1) / Block;
	BlocksY = (H + Block - 1) / Block;
	Comps.SetNum(BlocksX * BlocksY * NumMeshes);
	const double T0 = FPlatformTime::Seconds();
	for (int32 By = 0; By < BlocksY; ++By) { for (int32 Bx = 0; Bx < BlocksX; ++Bx) { RebuildBlock(Bx, By); } }
	int32 Count = 0;
	for (UInstancedStaticMeshComponent* C : Comps) { Count += C ? C->GetInstanceCount() : 0; }
	UE_LOG(LogWb, Display, TEXT("LogWb: cover drawn in %.1f ms: %d instances"), (FPlatformTime::Seconds() - T0) * 1000.0, Count);
}

void AWbCover::RebuildBlock(int32 Bx, int32 By)
{
	if (Bx < 0 || By < 0 || Bx >= BlocksX || By >= BlocksY || !Land) { return; }
	const wbg::Core& Core = Game->Core();
	FWbAssets& Assets = Game->Assets();
	const FWbTune& Tune = FWbTune::Get();
	TArray<FTransform> Xf[NumMeshes];
	TArray<float> Hue[NumMeshes];
	const double Ts = Wb::TileUU, Lu = Wb::LevelUU;
	const bool bLow = Game->Settings().Preset == 0;
	const float Lush = bLow ? 0.0f : Tune.F(TEXT("cover.grass"), 1.0f), Undergrowth = Tune.F(TEXT("cover.undergrowth"), 1.0f), Shore = bLow ? 0.0f : Tune.F(TEXT("cover.shore"), 1.0f);

	auto TileAt = [&](int32 X, int32 Y)
	{
		if (X < 0 || Y < 0 || X >= W || Y >= H) { wbg::Tile Out; Out.water = true; return Out; }
		return Core.tile(X, Y);
	};
	// A plant at map position (Mx, My) in tiles: on the ground (or at Z when given), turned by Yaw, leaning with the
	// ground's slope when bAlign (patches of grass and flowers on a hillside).
	auto Add = [&](int32 M, double Mx, double My, double Yaw, double S, bool bAlign, uint32 R, double ZOverride = -1e9)
	{
		const double Z = ZOverride > -1e8 ? ZOverride : Land->SurfaceLevel(Mx, My) * Lu;
		FQuat Q(FVector::UpVector, Yaw);
		if (bAlign)
		{
			const double D = 0.06;
			const double Dzx = (Land->GroundLevel(Mx + D, My) - Land->GroundLevel(Mx - D, My)) * Lu / (2.0 * D * Ts);
			const double Dzy = -(Land->GroundLevel(Mx, My + D) - Land->GroundLevel(Mx, My - D)) * Lu / (2.0 * D * Ts);
			const FVector N = FVector(-Dzx, -Dzy, 1.0).GetSafeNormal();
			Q = FQuat::FindBetweenNormals(FVector::UpVector, N) * Q;
		}
		Xf[M].Add(FTransform(Q, FVector(Mx * Ts, -My * Ts, Z), FVector(S)));
		Hue[M].Add(float(Rand01(Hash(R + 31u)) * 2.0 - 1.0));
	};

	const int32 X0 = Bx * Block, Y0 = By * Block, X1 = FMath::Min(X0 + Block, W), Y1 = FMath::Min(Y0 + Block, H);
	for (int32 Y = Y0; Y < Y1; ++Y)
	{
		for (int32 X = X0; X < X1; ++X)
		{
			const wbg::Tile T = Core.tile(X, Y);
			const uint32 Seed = Hash(uint32(X) * 73856093u ^ uint32(Y) * 19349663u);
			int32 LandAround = 0, TreesAround = 0;
			bool bNearBuilt = false;        // track, a foundation or a structure next door: keep the cover off its edge
			FVector2D TowardWood(0, 0);
			for (int32 Dy = -1; Dy <= 1; ++Dy)
			{
				for (int32 Dx = -1; Dx <= 1; ++Dx)
				{
					if (Dx == 0 && Dy == 0) { continue; }
					const wbg::Tile N = TileAt(X + Dx, Y + Dy);
					if (!N.water) { ++LandAround; }
					if (N.pieces != 0 || N.foundation || N.bridge_head || N.tunnel_mouth || N.structure != 0) { bNearBuilt = true; }
					if (N.trees > 0 && !N.water) { TreesAround += N.trees; TowardWood += FVector2D(Dx, Dy) * N.trees; }
				}
			}
			if (T.water)
			{
				// Reeds in the shallows along a bank; lilies a little further out.
				if (Shore <= 0.0f) { continue; }
				static const FIntPoint Sides[4] = { FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1) };
				for (int32 s = 0; s < 4; ++s)
				{
					const wbg::Tile N = TileAt(X + Sides[s].X, Y + Sides[s].Y);
					if (N.water || N.pieces || N.bridge_head) { continue; }
					const uint32 R = Hash(Seed + 101u * (s + 1));
					if (Rand01(R) > 0.8 * Shore) { continue; }
					const double Along = 0.15 + 0.7 * Rand01(Hash(R + 1)), In = 0.06 + 0.16 * Rand01(Hash(R + 2));
					double Mx = X + 0.5, My = Y + 0.5;
					if (Sides[s].X != 0) { Mx = Sides[s].X < 0 ? X + In : X + 1 - In; My = Y + Along; }
					else { My = Sides[s].Y < 0 ? Y + In : Y + 1 - In; Mx = X + Along; }
					const int32 M = Rand01(Hash(R + 3)) < 0.6 ? MReeds + (R >> 4) % 2 : MRushes + (R >> 5) % 2;
					Add(M, Mx, My, Rand01(Hash(R + 4)) * 2.0 * PI, 0.8 + 0.4 * Rand01(Hash(R + 5)), false, R, Land->GroundLevel(Mx, My) * Lu);
				}
				if (Rand01(Hash(Seed + 7u)) < (LandAround == 0 ? 0.3 : 0.22) * Shore)
				{
					bool bNear = false;
					for (int32 Dy = -2; Dy <= 2 && !bNear; ++Dy) { for (int32 Dx = -2; Dx <= 2; ++Dx) { if (!TileAt(X + Dx, Y + Dy).water) { bNear = true; break; } } }
					if (bNear)
					{
						const uint32 R = Hash(Seed + 9u);
						Add(MLily + (R & 1), X + 0.2 + 0.6 * Rand01(R), Y + 0.2 + 0.6 * Rand01(Hash(R + 1)), Rand01(Hash(R + 2)) * 2.0 * PI, 0.8 + 0.5 * Rand01(Hash(R + 3)),
							false, R, AWbLand::WaterLevel() * Lu + 1.0);
					}
				}
				continue;
			}
			if (T.pieces != 0 || T.foundation || T.bridge_head || T.tunnel_mouth || T.structure != 0) { continue; }

			// The trees the core counts: the same spots as 1a (scattered from the tile's number, room between them).
			FVector2D Spots[24];
			double SpotR[24];
			int32 NumSpots = 0;
			for (int32 k = 0; k < FMath::Min<int32>(T.trees, 4); ++k)
			{
				const uint32 R = Hash(Seed + k * 977u);
				FVector2D Spot(0.5, 0.5);
				for (int32 Try = 0; Try < 8; ++Try)
				{
					const uint32 Q = Hash(R + Try * 7919u);
					Spot = FVector2D(0.06 + (Q & 1023) / 1023.0 * 0.88, 0.06 + ((Q >> 10) & 1023) / 1023.0 * 0.88);
					bool bFree = true;
					for (int32 j = 0; j < NumSpots; ++j) { if (FVector2D::Distance(Spot, Spots[j]) < 0.3) { bFree = false; break; } }
					if (bFree) { break; }
				}
				int32 CoreKind = FMath::Clamp<int32>(T.tree_kind, 0, 3);
				const uint32 Mix = (R >> 24) & 15;
				if (CoreKind < 3 && Mix < 5) { CoreKind = (CoreKind + 1 + (Mix & 1)) % 3; }
				else if (CoreKind == 3 && Mix < 2) { CoreKind = 2; }
				else if (CoreKind < 3 && Mix == 15) { CoreKind = 3; }
				const int32 Kind = TreeKindFor(CoreKind, Hash(R + 17u), T.trees == 1 && TreesAround == 0);
				const uint32 Vr = (R >> 16) & 7;
				const int32 Variant = Vr > 3 ? 0 : (Vr > 1 ? 1 : 2);
				const float S = 0.72f + ((R >> 20) & 255) / 255.0f * 0.3f;      // as 1a: a little small on their tiles
				int32 M = Kind * 3 + Variant;
				const double Yaw = FMath::DegreesToRadians(double((R >> 4) % 360));
				Add(M, X + Spot.X, Y + Spot.Y, Yaw, S, false, R);      // without the look-2 trees: the 1a tree of that kind (below)
				Spots[NumSpots] = Spot;
				SpotR[NumSpots++] = 0.14;
			}
			auto Free = [&](uint32 R, double Radius, double Margin, FVector2D Bias, FVector2D& Out, double Pull = 0.0, FVector2D Centre = FVector2D(0.5, 0.5))
			{
				if (bNearBuilt) { Margin = FMath::Max(Margin, Radius + 0.17); }
				for (int32 Try = 0; Try < 10 && NumSpots < 24; ++Try)
				{
					const uint32 Q = Hash(R + Try * 6151u);
					FVector2D P(Margin + Rand01(Q) * (1.0 - 2.0 * Margin), Margin + Rand01(Hash(Q + 1)) * (1.0 - 2.0 * Margin));
					P = FMath::Lerp(P, Centre, Pull);
					P = FVector2D(FMath::Clamp(P.X + Bias.X, Margin, 1.0 - Margin), FMath::Clamp(P.Y + Bias.Y, Margin, 1.0 - Margin));
					bool bOk = true;
					for (int32 j = 0; j < NumSpots; ++j) { if (FVector2D::Distance(P, Spots[j]) < Radius + SpotR[j]) { bOk = false; break; } }
					if (!bOk) { continue; }
					Spots[NumSpots] = P;
					SpotR[NumSpots++] = Radius;
					Out = P;
					return true;
				}
				return false;
			};
			// Ground cover: undergrowth in and at the edge of woods; grass and flowers on the meadows.
			const double Lushness = VNoise(X / 4.5, Y / 4.5, 11u) * 0.7 + VNoise(X / 1.7, Y / 1.7, 23u) * 0.3;
			const double Flowery = VNoise(X / 3.3 + 7.0, Y / 3.3, 37u);
			auto Count = [&](double N, uint32 R) { return int32(FMath::Max(0.0, N + Rand01(R))); };
			FVector2D P;
			if (T.trees > 0)
			{
				const double Dense = Undergrowth * (0.6 + 0.25 * T.trees);
				for (int32 k = 0, n = bLow ? 0 : Count(1.5 * Dense, Seed >> 3); k < n; ++k)
				{
					const uint32 R = Hash(Seed + 211u * (k + 1));
					if (Free(R, 0.05, 0.06, FVector2D(0, 0), P)) { Add(MFern + (R & 1), X + P.X, Y + P.Y, Rand01(Hash(R + 1)) * 2.0 * PI, 0.8 + 0.6 * Rand01(Hash(R + 2)), true, R); }
				}
				for (int32 k = 0, n = Count((T.trees >= 2 ? 1.2 : 0.4) * Dense, Seed >> 5); k < n; ++k)
				{
					const uint32 R = Hash(Seed + 307u * (k + 1));
					if (Free(R, 0.07, 0.06, FVector2D(0, 0), P)) { Add(MBush + (R % 3), X + P.X, Y + P.Y, Rand01(Hash(R + 1)) * 2.0 * PI, 0.75 + 0.5 * Rand01(Hash(R + 2)), false, R); }
				}
				// young trees at a wood's edge (inside, they closed the meadow between the trees: more forest than the target)
				if (TreesAround < 10 && Rand01(Hash(Seed + 401u)) < 0.5 * Undergrowth)
				{
					const uint32 R = Hash(Seed + 409u);
					if (Free(R, 0.08, 0.08, FVector2D(0, 0), P)) { Add(MSapling + (R % 3), X + P.X, Y + P.Y, Rand01(Hash(R + 1)) * 2.0 * PI, 0.8 + 0.5 * Rand01(Hash(R + 2)), false, R); }
				}
			}
			else if (TreesAround > 0)
			{
				// the edge of a wood: bushes, young trees and ferns on the side towards it
				const FVector2D Bias = TowardWood.GetSafeNormal() * 0.22;
				const double Edge = Undergrowth * FMath::Min(1.0, TreesAround / 6.0);
				for (int32 k = 0, n = Count(1.6 * Edge, Seed >> 6); k < n; ++k)
				{
					const uint32 R = Hash(Seed + 503u * (k + 1));
					if (Free(R, 0.07, 0.07, Bias, P)) { Add(MBush + (R % 3), X + P.X, Y + P.Y, Rand01(Hash(R + 1)) * 2.0 * PI, 0.7 + 0.5 * Rand01(Hash(R + 2)), false, R); }
				}
				for (int32 k = 0, n = Count(0.8 * Edge, Seed >> 8); k < n; ++k)
				{
					const uint32 R = Hash(Seed + 601u * (k + 1));
					if (Free(R, 0.08, 0.08, Bias, P)) { Add(MSapling + (R % 3), X + P.X, Y + P.Y, Rand01(Hash(R + 1)) * 2.0 * PI, 0.75 + 0.5 * Rand01(Hash(R + 2)), false, R); }
				}
				for (int32 k = 0, n = bLow ? 0 : Count(1.3 * Edge, Seed >> 9); k < n; ++k)
				{
					const uint32 R = Hash(Seed + 701u * (k + 1));
					if (Free(R, 0.05, 0.06, Bias, P)) { Add(MFern + (R & 1), X + P.X, Y + P.Y, Rand01(Hash(R + 1)) * 2.0 * PI, 0.8 + 0.5 * Rand01(Hash(R + 2)), true, R); }
				}
			}
			else if (Rand01(Hash(Seed + 801u)) < 0.035 * Undergrowth)
			{
				const uint32 R = Hash(Seed + 809u);
				if (Free(R, 0.07, 0.1, FVector2D(0, 0), P)) { Add(MBush + (R % 3), X + P.X, Y + P.Y, Rand01(Hash(R + 1)) * 2.0 * PI, 0.8 + 0.4 * Rand01(Hash(R + 2)), false, R); }
			}
			// patches of long grass and wildflowers: many where the meadow is lush, few in woods, none on the sand
			const double NPatch = Lush * (T.trees > 0 ? 0.8 : 1.2 + 10.0 * Lushness * Lushness);
			for (int32 k = 0, n = Count(NPatch, Seed >> 11); k < n; ++k)
			{
				const uint32 R = Hash(Seed + 907u * (k + 1));
				// patches gather round a spot of the tile (swathes of long grass, a corner of flowers), not spread evenly
				const FVector2D Centre(0.2 + 0.6 * Rand01(Hash(Seed + 1301u)), 0.2 + 0.6 * Rand01(Hash(Seed + 1303u)));
				if (!Free(R, 0.07, 0.1, FVector2D(0, 0), P, 0.45, Centre)) { continue; }
				if (Land->GroundLevel(X + P.X, Y + P.Y) * Lu < 150.0) { continue; }      // the shore's sand strip stays bare
				const bool bFlowers = Rand01(Hash(R + 3)) < 0.15 + 0.7 * Flowery * Flowery;
				Add((bFlowers ? MFlowers : MGrass) + (R % 3), X + P.X, Y + P.Y, Rand01(Hash(R + 1)) * 2.0 * PI, 0.7 + 0.8 * Rand01(Hash(R + 2)), true, R);
			}
			// reeds and rushes where a shore tile dips to the water
			if (T.shore && Shore > 0.0f)
			{
				int32 Placed = 0;
				for (int32 k = 0; k < 16 && Placed < 5; ++k)
				{
					const uint32 R = Hash(Seed + 1009u * (k + 1));
					const double U = 0.08 + 0.84 * Rand01(R), V = 0.08 + 0.84 * Rand01(Hash(R + 1));
					const double Lv = Land->GroundLevel(X + U, Y + V);
					if (Lv > 0.25 || Rand01(Hash(R + 2)) > 0.9 * Shore) { continue; }
					const int32 M = Rand01(Hash(R + 3)) < 0.6 ? MReeds + (R >> 4) % 2 : MRushes + (R >> 5) % 2;
					Add(M, X + U, Y + V, Rand01(Hash(R + 4)) * 2.0 * PI, 0.8 + 0.4 * Rand01(Hash(R + 5)), false, R, Lv * Lu);
					++Placed;
				}
			}
		}
	}

	const float SinkFar = Tune.F(TEXT("cover.fade_far_m"), 4500.0f) * 100.0f;
	const float TreeWindFar = Tune.F(TEXT("tree.wind_far_m"), 6000.0f) * 100.0f;
	for (int32 M = 0; M < NumMeshes; ++M)
	{
		TObjectPtr<UInstancedStaticMeshComponent>& Comp = Comps[(By * BlocksX + Bx) * NumMeshes + M];
		if (!Comp)
		{
			if (Xf[M].Num() == 0) { continue; }
			FName Name = MeshName(M);
			if (!Assets.HasArt(Name))
			{
				if (M >= MGrass) { continue; }        // cover without art: nothing (no stand-ins)
				Name = FName(*FString::Printf(TEXT("tree_%s_%s"), TreeKinds1a[M / 3], M % 3 == 2 ? TEXT("s") : TEXT("l")));
			}
			Comp = NewObject<UInstancedStaticMeshComponent>(this);
			Comp->SetupAttachment(RootComponent);
			Comp->SetStaticMesh(Assets.Mesh(Name));
			OverridePlantMaterials(Comp);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetCastShadow(CastsShadow(M));
			Comp->NumCustomDataFloats = 1;
			// the wind does not re-render the cached virtual shadow pages every frame (the shadows keep the plants' rest
			// shape; at the game camera the difference is a few centimetres)
			if (Tune.F(TEXT("tree.rigid_shadows"), 1.0f) > 0.5f) { Comp->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid; }
			if (Sinks(M))
			{
				// sunk into the ground by the material before this distance: culled, never seen to go
				Comp->SetCullDistances(0, int32(SinkFar * 1.05f));
				Comp->bAffectDistanceFieldLighting = false;
			}
			else { Comp->WorldPositionOffsetDisableDistance = int32(TreeWindFar * 1.05f); }
			Comp->RegisterComponent();
		}
		Comp->ClearInstances();
		if (Xf[M].Num() > 0)
		{
			Comp->AddInstances(Xf[M], false, false, false);
			for (int32 i = 0; i < Hue[M].Num(); ++i) { Comp->SetCustomDataValue(i, 0, Hue[M][i], i == Hue[M].Num() - 1); }
		}
	}
}
