#include "WbCover.h"
#include "WbWorld.h"     // world-game: river banks as shore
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

	/** flora-2, the one place that says nothing grows on a tile and crowns keep off it. The world's roads, houses and
	 *  rocks join here. */
	bool Built(const wbg::Tile& T)
	{
		return T.pieces != 0 || T.foundation || T.bridge_head || T.tunnel_mouth || T.structure != 0 || T.station != 0 || T.depot != 0 || T.taken()   // taken: the world's roads, houses and rivers
			|| T.field != 0   // night-fields: farm fields (their hedges are WbWorld's)
			|| T.works != 0;  // game-age 2b: a camp, pit, mine or works: its yard is its own ground (art-age saw grass growing through the yards)
	}
	/** flora-2, the one place that says a tile is water: reeds along its banks, lilies and stones on it. The world's
	 *  rivers join here (and their banks are then shore: the land tiles next to a Wet one). */
	bool Wet(const wbg::Tile& T) { return T.water; }

	double Smooth(double A, double B, double X) { const double T = FMath::Clamp((X - A) / (B - A), 0.0, 1.0); return T * T * (3.0 - 2.0 * T); }
	float SrgbToLinear(float C) { return C <= 0.04045f ? C / 12.92f : FMath::Pow((C + 0.055f) / 1.055f, 2.4f); }

	// The meshes (art/blender/tiles/foliage.py). Trees: kind x 3 variants (a large, b middle, c small); then the cover.
	enum : int32
	{
		KOak = 0, KLime, KBirch, KPoplar, KHawthorn, KFruit, KSpruce, KPine, NumTreeKinds,
		MGrass = NumTreeKinds * 3, MFlowers = MGrass + 3, MFern = MFlowers + 3, MBush = MFern + 2, MSapling = MBush + 3,
		MReeds = MSapling + 3, MRushes = MReeds + 2, MLily = MRushes + 2,
		// flora-2: small things
		MRock = MLily + 2, MStones = MRock + 3, MLog = MStones + 1, MStump = MLog + 2, MMole = MStump + 2, MBramble = MMole + 1,
		NumMeshes = MBramble + 2
	};
	const TCHAR* const TreeKindNames[NumTreeKinds] = { TEXT("oak"), TEXT("lime"), TEXT("birch"), TEXT("poplar"), TEXT("hawthorn"), TEXT("fruit"), TEXT("spruce"), TEXT("pine") };
	// When the look-2 trees are not imported: the 1a tree drawn instead (large for a and b, small for c).
	const TCHAR* const TreeKinds1a[NumTreeKinds] = { TEXT("oak"), TEXT("lime"), TEXT("birch"), TEXT("lime"), TEXT("oak"), TEXT("oak"), TEXT("spruce"), TEXT("spruce") };
	// The crowns' reach (m, at scale 1) of each kind's a, b and c (the art's measured half-widths, a little inside them):
	// how far a tree must stand from a track or a building so its crown keeps off it.
	const double CrownM[NumTreeKinds][3] = { { 5.8, 4.2, 3.8 }, { 4.4, 4.0, 2.8 }, { 2.9, 2.1, 1.8 }, { 2.2, 1.8, 1.5 }, { 2.8, 2.0, 1.7 },
		{ 3.1, 2.4, 2.1 }, { 3.0, 2.5, 2.0 }, { 3.1, 2.6, 2.1 } };

	FName MeshName(int32 M)
	{
		if (M < MGrass) { return FName(*FString::Printf(TEXT("tree2_%s_%c"), TreeKindNames[M / 3], TCHAR('a' + M % 3))); }
		struct FRange { int32 First, Count; const TCHAR* Name; };
		static const FRange Ranges[] = { { MGrass, 3, TEXT("cover_grass") }, { MFlowers, 3, TEXT("cover_flowers") }, { MFern, 2, TEXT("cover_fern") },
			{ MBush, 3, TEXT("cover_bush") }, { MSapling, 3, TEXT("cover_sapling") }, { MReeds, 2, TEXT("shore_reeds") }, { MRushes, 2, TEXT("shore_rushes") },
			{ MLily, 2, TEXT("shore_lily") }, { MRock, 3, TEXT("cover_rock") }, { MLog, 2, TEXT("cover_log") }, { MStump, 2, TEXT("cover_stump") },
			{ MMole, 1, TEXT("cover_molehills") }, { MBramble, 2, TEXT("cover_bramble") } };
		if (M == MStones) { return FName(TEXT("cover_rock_stones")); }
		for (const FRange& R : Ranges) { if (M >= R.First && M < R.First + R.Count) { return FName(*FString::Printf(TEXT("%s_%c"), R.Name, TCHAR('a' + M - R.First))); } }
		return NAME_None;
	}
	bool CastsShadow(int32 M) { return M < MGrass || (M >= MFern && M < MReeds) || (M >= MRock && M < MStones) || (M >= MLog && M < MMole) || M >= MBramble; }
	bool Sinks(int32 M) { return M >= MGrass && M < MFern; }

	/** Which look-2 tree for the core's kind (0..2 broadleaf, 3 conifer) and a hash; lone trees may be fruit trees, closed
	 *  woods are mostly broad oaks and limes (their crowns close the canopy). */
	int32 TreeKindFor(int32 CoreKind, uint32 R, bool bLone, bool bDense)
	{
		const double U = Rand01(R);
		if (bDense)
		{
			switch (CoreKind)
			{
			case 0: return U < 0.55 ? KOak : U < 0.86 ? KLime : KBirch;
			case 1: return U < 0.50 ? KLime : U < 0.80 ? KOak : KBirch;
			case 2: return U < 0.42 ? KBirch : U < 0.68 ? KOak : U < 0.90 ? KLime : KPoplar;
			default: return U < 0.8 ? KSpruce : KPine;
			}
		}
		switch (CoreKind)
		{
		case 0: return bLone && U < 0.12 ? KFruit : U < 0.48 ? KOak : U < 0.70 ? KLime : U < 0.84 ? KHawthorn : KBirch;
		case 1: return bLone && U < 0.08 ? KFruit : U < 0.42 ? KLime : U < 0.66 ? KBirch : U < 0.84 ? KOak : KPoplar;
		case 2: return U < 0.46 ? KBirch : U < 0.66 ? KPoplar : U < 0.84 ? KOak : KLime;
		default: return U < 0.7 ? KSpruce : KPine;
		}
	}
}

double AWbCover::FlowerAt(double X, double Y)
{
	return Smooth(0.50, 0.74, VNoise(X / 3.3 + 7.0, Y / 3.3, 37u) * 0.75 + VNoise(X / 1.3 + 2.0, Y / 1.3, 41u) * 0.25);
}

double AWbCover::LongAt(double X, double Y)
{
	return Smooth(0.42, 0.70, VNoise(X / 4.5, Y / 4.5, 11u) * 0.7 + VNoise(X / 1.7, Y / 1.7, 23u) * 0.3);
}

double AWbCover::FlowerFamilyAt(double X, double Y)
{
	return VNoise(X / 2.8 + 5.0, Y / 2.8, 71u);
}

FColor AWbCover::GroundCode(const UWbGame* InGame, int32 Px, int32 Py, bool bSand)
{
	const float Wood = WoodAt(InGame, Px, Py);
	const double Open = 1.0 - FMath::Min(1.0, Wood * 2.0);
	const double Fl = bSand ? 0.0 : FlowerAt(Px, Py) * Open, Lg = bSand ? 0.0 : LongAt(Px, Py) * Open;
	const double B = Wood > 0.02f ? 0.3 + 0.7 * Wood : 0.1;
	// alpha: land (over 0.5); 0.55..1 carries the flower drift's colour family (white, yellow, lilac)
	const double A = bSand ? 0.6 : 0.55 + 0.45 * FlowerFamilyAt(Px, Py);
	return FColor(uint8(Fl * 255.0 + 0.5), uint8(Lg * 255.0 + 0.5), uint8(B * 255.0 + 0.5), uint8(A * 255.0 + 0.5));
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
	I->SetVectorParameterValue(TEXT("WindWave"), FLinearColor(T.F(TEXT("wind.gust_m"), 55.0f), T.F(TEXT("wind.gust_mps"), 9.0f), T.F(TEXT("wind.flutter"), 1.0f),
		T.F(TEXT("tree.sway"), 1.0f)));
	I->SetVectorParameterValue(TEXT("Cover"), FLinearColor(T.F(TEXT("cover.fade_near_m"), 3000.0f) * 100.0f, T.F(TEXT("cover.fade_far_m"), 4500.0f) * 100.0f,
		T.F(TEXT("tree.wind_near_m"), 4500.0f) * 100.0f, T.F(TEXT("tree.wind_far_m"), 6000.0f) * 100.0f));
}

void AWbCover::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (FWbTune::Get().Revision != TuneRevision)
	{
		ApplyWind();
		ApplyFlora();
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

UMaterialInterface* AWbCover::Tuned(UMaterialInterface* Base, const FString& Prefix)
{
	if (!Base) { return nullptr; }
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this);
	TunedMids.Add(Mid);
	TunedPrefixes.Add(Prefix);
	ApplyTuned(Mid, Prefix);
	return Mid;
}

void AWbCover::TuneLive(UMaterialInstanceDynamic* Mid, const FString& Prefix)
{
	if (!Mid) { return; }
	TunedMids.Add(Mid);
	TunedPrefixes.Add(Prefix);
	ApplyTuned(Mid, Prefix);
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

UMaterialInterface* AWbCover::FloraMaterial(UMaterialInterface* Base)
{
	if (!Base || !Base->GetName().StartsWith(TEXT("MI_fo2_"))) { return Base; }
	if (const TObjectPtr<UMaterialInstanceDynamic>* Found = Flora.Find(Base)) { return Found->Get(); }
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this);
	Flora.Add(Base, Mid);
	ApplyFlora();
	return Mid;
}

void AWbCover::ApplyFlora()
{
	const FWbTune& T = FWbTune::Get();
	for (const auto& It : Flora)
	{
		UMaterialInstanceDynamic* Mid = It.Value.Get();
		if (!Mid || !It.Key) { continue; }
		const FString Key = FString(TEXT("flora.")) + It.Key->GetName().Mid(3);     // MI_fo2_leaf_oak -> flora.fo2_leaf_oak
		Mid->ClearParameterValues();
		// look-c: the whole picture's grade on top of flora-2's colours: plant.grade multiplies every leaf and needle's
		// Tint (linear), plant.grade_grass the grass, ferns, reeds and lilies; plant.transmit scales the light through the
		// leaves and needles
		const FString Slot = It.Key->GetName().Mid(3);
		const bool bTree = Slot.StartsWith(TEXT("fo2_leaf")) || Slot.StartsWith(TEXT("fo2_needle"));
		const bool bLow = Slot == TEXT("fo2_grass") || Slot == TEXT("fo2_fern") || Slot == TEXT("fo2_reed") || Slot == TEXT("fo2_lily");
		const FLinearColor Grade = bTree ? T.C(TEXT("plant.grade"), FLinearColor::White) : bLow ? T.C(TEXT("plant.grade_grass"), FLinearColor::White) : FLinearColor::White;
		FLinearColor Tint;
		bool bTint = It.Key->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint);
		if (T.Has(*Key))
		{
			const FLinearColor C = T.C(*Key, FLinearColor::White);
			Tint = FLinearColor(SrgbToLinear(C.R), SrgbToLinear(C.G), SrgbToLinear(C.B), 1.0f);
			bTint = true;
		}
		if (bTint) { Mid->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Tint.R * Grade.R, Tint.G * Grade.G, Tint.B * Grade.B, 1.0f)); }
		const FString Hue = Key + TEXT(".hue"), Transmit = Key + TEXT(".transmit");
		if (T.Has(*Hue)) { Mid->SetScalarParameterValue(TEXT("InstanceHue"), T.F(*Hue, 1.0f)); }
		float Tr = 0.8f;
		const bool bTr = T.Has(*Transmit) ? (Tr = T.F(*Transmit, 0.8f), true) : It.Key->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("TransmitAmount")), Tr);
		if (bTr) { Mid->SetScalarParameterValue(TEXT("TransmitAmount"), Tr * (bTree ? T.F(TEXT("plant.transmit"), 1.0f) : 1.0f)); }
		ApplyTuned(Mid, FString(TEXT("plant.")) + Slot + TEXT("."));
		// how much more the woody plants move when seen from further away (the material's FarSway; grass keeps its own)
		if (T.Has(TEXT("tree.far_sway")) && !Key.Contains(TEXT("grass")) && !Key.Contains(TEXT("flower")))
		{
			Mid->SetScalarParameterValue(TEXT("FarSway"), T.F(TEXT("tree.far_sway"), 1.5f));
		}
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

void AWbCover::RebuildArea(const FIntRect& Tiles)
{
	if (Tiles.Area() <= 0) { return; }
	for (int32 By = (Tiles.Min.Y - 1) / Block; By <= (Tiles.Max.Y + 1) / Block; ++By) { for (int32 Bx = (Tiles.Min.X - 1) / Block; Bx <= (Tiles.Max.X + 1) / Block; ++Bx) { RebuildBlock(FMath::Max(0, Bx), FMath::Max(0, By)); } }
}

void AWbCover::SetHidden(const FIntRect& Tiles)
{
	if (Tiles == Hidden) { return; }
	const FIntRect Was = Hidden;
	Hidden = Tiles;
	RebuildArea(Was);
	RebuildArea(Tiles);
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
	// flora-2: small things (boulders, logs, stumps, molehills, brambles), the wood's canopy, the lone old trees
	const float Small = Tune.F(TEXT("cover.small"), 1.0f), Canopy = Tune.F(TEXT("tree.canopy"), 1.0f), OldTrees = Tune.F(TEXT("tree.old"), 1.0f);
	// the closed wood's cost (2 ms at the thickest woods with the large variants): lean = the small variant grown to the
	// large one's reach (about half the triangles, the same crown cover); young = a young tree under the old crowns
	const bool bCanopyLean = Tune.F(TEXT("tree.canopy_lean"), 1.0f) > 0.5f, bCanopyYoung = Tune.F(TEXT("tree.canopy_young"), 0.0f) > 0.5f;
	const float NearBuiltScale = Tune.F(TEXT("tree.near_built_scale"), 0.6f);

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
	auto Turn = [](uint32 R) { return Rand01(Hash(R + 1)) * 2.0 * PI; };

	const int32 X0 = Bx * Block, Y0 = By * Block, X1 = FMath::Min(X0 + Block, W), Y1 = FMath::Min(Y0 + Block, H);
	for (int32 Y = Y0; Y < Y1; ++Y)
	{
		for (int32 X = X0; X < X1; ++X)
		{
			const wbg::Tile T = Core.tile(X, Y);
			const uint32 Seed = Hash(uint32(X) * 73856093u ^ uint32(Y) * 19349663u);
			int32 LandAround = 0, TreesAround = 0, NumBuilt = 0;
			FIntPoint BuiltN[8];             // the built neighbours: crowns keep off them
			bool bNearBuilt = false;        // track, a foundation or a structure next door: keep the cover off its edge
			FVector2D TowardWood(0, 0);
			for (int32 Dy = -1; Dy <= 1; ++Dy)
			{
				for (int32 Dx = -1; Dx <= 1; ++Dx)
				{
					if (Dx == 0 && Dy == 0) { continue; }
					const wbg::Tile N = TileAt(X + Dx, Y + Dy);
					if (!Wet(N)) { ++LandAround; }
					if (Built(N)) { bNearBuilt = true; BuiltN[NumBuilt++] = FIntPoint(Dx, Dy); }
					if (N.trees > 0 && !Wet(N)) { TreesAround += N.trees; TowardWood += FVector2D(Dx, Dy) * N.trees; }
				}
			}
			if (Wet(T))
			{
				if (Shore <= 0.0f) { continue; }
				// Reeds in the shallows along a bank, in beds where the bank is reedy (a soft field along the shores) and as a
				// few stems elsewhere; lilies in groups a little further out; now and then stones breaking the surface.
				const double Reedy = VNoise(X / 2.6 + 3.3, Y / 2.6, 53u);
				static const FIntPoint Sides[4] = { FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1) };
				int32 Banks = 0;
				for (int32 s = 0; s < 4; ++s)
				{
					const wbg::Tile N = TileAt(X + Sides[s].X, Y + Sides[s].Y);
					if (Wet(N) || Built(N)) { continue; }
					++Banks;
					const uint32 Rs = Hash(Seed + 101u * (s + 1));
					const bool bBed = Reedy > 0.52;
					const int32 N0 = bBed ? 3 + int32(Rs % 3) : (Rand01(Rs) < 0.55 ? 1 : 0);
					const int32 Num = int32(N0 * Shore + 0.5f);
					const double BedAt = 0.2 + 0.6 * Rand01(Hash(Rs + 9));
					for (int32 k = 0; k < Num; ++k)
					{
						const uint32 R = Hash(Rs + 37u * (k + 1));
						const double Along = bBed ? FMath::Clamp(BedAt + (Rand01(Hash(R + 1)) - 0.5) * 0.55, 0.06, 0.94) : 0.12 + 0.76 * Rand01(Hash(R + 1));
						const double In = bBed ? 0.05 + 0.26 * Rand01(Hash(R + 2)) : 0.05 + 0.14 * Rand01(Hash(R + 2));
						double Mx = X + 0.5, My = Y + 0.5;
						if (Sides[s].X != 0) { Mx = Sides[s].X < 0 ? X + In : X + 1 - In; My = Y + Along; }
						else { My = Sides[s].Y < 0 ? Y + In : Y + 1 - In; Mx = X + Along; }
						const double Pick = Rand01(Hash(R + 3));
						const int32 M = bBed ? (k == 0 || Pick < 0.45 ? MReeds + 1 : Pick < 0.8 ? MReeds : MRushes + (R >> 5) % 2)
							: (Pick < 0.5 ? MReeds + (R >> 4) % 2 : MRushes + (R >> 5) % 2);
						Add(M, Mx, My, Rand01(Hash(R + 4)) * 2.0 * PI, 0.8 + 0.45 * Rand01(Hash(R + 5)), false, R, Land->GroundLevel(Mx, My) * Lu);
					}
				}
				// lilies in groups in sheltered water by the bank (a tile with land on a side or a corner), not over open water
				const double Lilyish = VNoise(X / 3.1 + 11.0, Y / 3.1, 61u);
				const bool bNear = Banks > 0 || LandAround > 0;
				if (bNear)
				{
					const bool bBay = Lilyish > 0.62;
					const double PLily = (bBay ? 0.85 : 0.05) * Shore;
					const int32 NLily = Rand01(Hash(Seed + 7u)) < PLily ? (bBay ? 1 + int32(Hash(Seed + 8u) % 2) : 1) : 0;
					for (int32 k = 0; k < NLily; ++k)
					{
						const uint32 R = Hash(Seed + 9u + 13u * k);
						Add(MLily + (k == 0 && bBay ? 1 : (R & 1)), X + 0.15 + 0.7 * Rand01(R), Y + 0.15 + 0.7 * Rand01(Hash(R + 1)), Rand01(Hash(R + 2)) * 2.0 * PI,
							0.8 + 0.5 * Rand01(Hash(R + 3)), false, R, AWbLand::WaterLevel() * Lu + 1.0);
					}
				}
				if (Banks > 0 && Small > 0.0f && Rand01(Hash(Seed + 1701u)) < 0.12 * Small)
				{
					// stones in the shallows: their tops just out of the water
					const uint32 R = Hash(Seed + 1703u);
					const double Mx = X + 0.15 + 0.7 * Rand01(R), My = Y + 0.15 + 0.7 * Rand01(Hash(R + 1));
					Add(Rand01(Hash(R + 2)) < 0.5 ? MStones : MRock + 2, Mx, My, Turn(R), 1.1 + 0.5 * Rand01(Hash(R + 3)), false, R, AWbLand::WaterLevel() * Lu - 14.0);
				}
				continue;
			}
			// world-game: roads, houses and rivers keep plants off; a river's banks are shore (reeds at the water's edge)
			if (T.river && Shore > 0.0f)
			{
				TArray<FVector> Spots;
				AWbWorld::RiverReedSpots(Game, X, Y, Spots);
				for (int32 k = 0; k < Spots.Num(); ++k)
				{
					const uint32 R = Hash(Seed + 1601u * (k + 1));
					if (Rand01(R) > 0.85 * Shore) { continue; }
					const int32 M = Rand01(Hash(R + 3)) < 0.6 ? MReeds + (R >> 4) % 2 : MRushes + (R >> 5) % 2;
					Add(M, Spots[k].X, Spots[k].Y, Rand01(Hash(R + 4)) * 2.0 * PI, 0.75 + 0.4 * Rand01(Hash(R + 5)), false, R, Spots[k].Z);
				}
			}
			if (Built(T) || AWbWorld::IsPlot(Game, X, Y)) { continue; }     // town-look: the town's drawn plots (gardens, the green)
			if (Hidden.Area() > 0 && X >= Hidden.Min.X - 1 && X < Hidden.Max.X + 1 && Y >= Hidden.Min.Y - 1 && Y < Hidden.Max.Y + 1) { continue; }     // step 3 round 2: a works ghost stands here (and its crowns' reach)

			// The trees the core counts. One or two: scattered from the tile's number, room between them (as 1a). Three or
			// four: a closed wood, the trees spread over the tile's four quarters and grown to old trees, so their crowns
			// meet. A lone tree in open land is now and then a big old one. Every crown keeps off a built neighbour.
			FVector2D Spots[28];
			double SpotR[28];
			int32 NumSpots = 0;
			const int32 NTrees = FMath::Min<int32>(T.trees, 4);
			const bool bDense = NTrees >= 3 && Canopy > 0.0f;
			const bool bLone = NTrees == 1 && TreesAround == 0;
			const int32 SkipCell = NTrees == 3 ? int32(Seed % 4) : -1;
			for (int32 k = 0, Cell = 0; k < NTrees; ++k, ++Cell)
			{
				const uint32 R = Hash(Seed + k * 977u);
				FVector2D Spot(0.5, 0.5);
				if (bDense)
				{
					if (Cell == SkipCell) { ++Cell; }
					const int32 Cx = Cell % 2, Cy = Cell / 2;
					Spot = FVector2D(0.27 + 0.46 * Cx + (Rand01(Hash(R + 5)) - 0.5) * 0.2, 0.27 + 0.46 * Cy + (Rand01(Hash(R + 6)) - 0.5) * 0.2);
					if (NTrees == 3 && ((Cell == 0 && SkipCell == 1) || (Cell == 2 && SkipCell == 3))) { Spot.X += 0.16; }      // fill the empty quarter
					if (NTrees == 3 && ((Cell == 1 && SkipCell == 0) || (Cell == 3 && SkipCell == 2))) { Spot.X -= 0.16; }
				}
				else
				{
					for (int32 Try = 0; Try < 8; ++Try)
					{
						const uint32 Q = Hash(R + Try * 7919u);
						Spot = FVector2D(0.06 + (Q & 1023) / 1023.0 * 0.88, 0.06 + ((Q >> 10) & 1023) / 1023.0 * 0.88);
						bool bFree = true;
						for (int32 j = 0; j < NumSpots; ++j) { if (FVector2D::Distance(Spot, Spots[j]) < 0.3) { bFree = false; break; } }
						if (bFree) { break; }
					}
				}
				int32 CoreKind = FMath::Clamp<int32>(T.tree_kind, 0, 3);
				const uint32 Mix = (R >> 24) & 15;
				if (CoreKind < 3 && Mix < 5) { CoreKind = (CoreKind + 1 + (Mix & 1)) % 3; }
				else if (CoreKind == 3 && Mix < 2) { CoreKind = 2; }
				else if (CoreKind < 3 && Mix == 15) { CoreKind = 3; }
				const bool bOld = bLone && Rand01(Hash(R + 23u)) < 0.6 * OldTrees;
				int32 Kind = TreeKindFor(CoreKind, Hash(R + 17u), bLone, bDense);
				if (bOld && Kind != KFruit && Kind != KSpruce && Kind != KPine) { Kind = Rand01(Hash(R + 29u)) < 0.65 ? KOak : KLime; }
				const uint32 Vr = (R >> 16) & 7;
				int32 Variant = Vr > 3 ? 0 : (Vr > 1 ? 1 : 2);
				const double U = ((R >> 20) & 255) / 255.0;
				double S = 0.64 + 0.42 * U;                                  // young to grown: a little small on their tiles
				if (bDense)
				{
					Variant = Vr > 2 ? 0 : 1;
					S = (0.96 + 0.28 * U) * (0.8 + 0.2 * Canopy);
					if (bCanopyLean) { S *= CrownM[Kind][Variant] / CrownM[Kind][2] * 0.95; Variant = 2; }
				}
				if (bOld) { Variant = 0; S = 1.12 + 0.3 * U; }
				// Trees beside track, roads and buildings stay low: from the tilted camera a tall tree hides a tile behind
				// it, and what is built must stay the clearest thing on the map (a low fringe, like a real line's verge).
				if (bNearBuilt) { S = FMath::Min(S, double(NearBuiltScale)); }
				// keep the crown off built neighbours (track corridors stay open): move the tree away, then shrink it to fit
				const double R0 = CrownM[Kind][Variant] * S / 16.0;
				double Rc = R0;
				for (int32 It = 0; It < 3 && NumBuilt > 0; ++It)
				{
					for (int32 b = 0; b < NumBuilt; ++b)
					{
						const FVector2D Lo(BuiltN[b].X, BuiltN[b].Y);
						const FVector2D Qn(FMath::Clamp(Spot.X, Lo.X, Lo.X + 1.0), FMath::Clamp(Spot.Y, Lo.Y, Lo.Y + 1.0));
						const FVector2D D = Spot - Qn;
						const double L = D.Size(), Need = Rc + 0.04;
						if (L < Need && L > 1e-6) { Spot += D / L * (Need - L); }
					}
					Spot = FVector2D(FMath::Clamp(Spot.X, 0.08, 0.92), FMath::Clamp(Spot.Y, 0.08, 0.92));
				}
				for (int32 b = 0; b < NumBuilt; ++b)
				{
					const FVector2D Lo(BuiltN[b].X, BuiltN[b].Y);
					const FVector2D Qn(FMath::Clamp(Spot.X, Lo.X, Lo.X + 1.0), FMath::Clamp(Spot.Y, Lo.Y, Lo.Y + 1.0));
					Rc = FMath::Min(Rc, FMath::Max(0.05, FVector2D::Distance(Spot, Qn) - 0.04));
				}
				if (Rc < R0) { S *= Rc / R0; }
				const int32 M = Kind * 3 + Variant;
				const double Yaw = FMath::DegreesToRadians(double((R >> 4) % 360));
				Add(M, X + Spot.X, Y + Spot.Y, Yaw, S, false, R);      // without the look-2 trees: the 1a tree of that kind (below)
				Spots[NumSpots] = Spot;
				SpotR[NumSpots++] = 0.14;
			}
			auto Free = [&](uint32 R, double Radius, double Margin, FVector2D Bias, FVector2D& Out, double Pull = 0.0, FVector2D Centre = FVector2D(0.5, 0.5))
			{
				if (bNearBuilt) { Margin = FMath::Max(Margin, Radius + 0.17); }
				for (int32 Try = 0; Try < 10 && NumSpots < 28; ++Try)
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
			auto Count = [&](double N, uint32 R) { return int32(FMath::Max(0.0, N + Rand01(R))); };
			FVector2D P;
			// a closed wood: a young tree in the middle, under the old crowns, so no hole stays in the canopy
			if (bDense && bCanopyYoung && !bNearBuilt && Rand01(Hash(Seed + 1501u)) < 0.75 * Canopy)
			{
				const uint32 R = Hash(Seed + 1503u);
				const FVector2D C(0.5, 0.5);
				Spots[NumSpots] = C;
				SpotR[NumSpots++] = 0.1;
				Add(MSapling + (R % 3), X + C.X + (Rand01(Hash(R + 3)) - 0.5) * 0.12, Y + C.Y + (Rand01(Hash(R + 4)) - 0.5) * 0.12, Turn(R), 1.35 + 0.5 * Rand01(Hash(R + 2)), false, R);
			}
			// Ground cover: undergrowth in and at the edge of woods; grass and flowers on the meadows.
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
			// flora-2, small things that reward a close look (drawn only): in woods a fallen log, a stump, a boulder; at a
			// wood's edge brambles, a stump; in open land now and then a boulder, molehills, a bramble patch
			if (Small > 0.0f)
			{
				const uint32 R = Hash(Seed + 1601u);
				const double U = Rand01(R);
				const double Sz = 0.8 + 0.45 * Rand01(Hash(R + 2));
				int32 M = -1;
				double Rad = 0.08;
				bool bAlign = true;
				const int32 Two = int32((R >> 3) & 1), Three = int32((R >> 3) % 3);
				if (T.trees >= 2) { M = U < 0.16 * Small ? MLog + Two : U < 0.30 * Small ? MStump + Two : U < 0.37 * Small ? MRock + Three : -1; Rad = 0.12; }
				else if (T.trees == 1 || TreesAround > 0) { M = U < 0.09 * Small ? MBramble + Two : U < 0.15 * Small ? MStump + Two : U < 0.19 * Small ? MRock + Three : -1; }
				else if (!bNearBuilt) { M = U < 0.035 * Small ? MRock + Three : (U < 0.065 * Small && !bLow) ? int32(MMole) : U < 0.08 * Small ? MBramble + Two : -1; }
				if (M >= MStump && M < MMole) { bAlign = false; }
				if (M >= MBramble) { bAlign = false; }
				// big enough to be seen at the closest zoom (a metre is 18 pixels there): old boulders and stumps
				double Grow = 1.0;
				if (M >= MRock && M < MStones) { Grow = 1.6 + 0.7 * Rand01(Hash(R + 5)); Rad = 0.13; }
				else if (M >= MStump && M < MMole) { Grow = 1.5; }
				else if (M >= MLog && M < MStump) { Grow = 1.15; }
				if (M >= 0 && Free(Hash(R + 7), Rad, 0.12, FVector2D(0, 0), P)) { Add(M, X + P.X, Y + P.Y, Turn(R), Sz * Grow, bAlign, R); }
			}
			// patches of long grass and wildflowers where the land's long grass and flower drifts are (the same fields as the
			// ground's colour: AWbCover::GroundCode), few in woods, none on the sand
			const double LgT = LongAt(X + 0.5, Y + 0.5), FlT = FlowerAt(X + 0.5, Y + 0.5);
			const double NPatch = Lush * (T.trees > 0 ? 0.8 : 1.0 + 8.0 * FMath::Max(LgT, FlT));
			for (int32 k = 0, n = Count(NPatch, Seed >> 11); k < n; ++k)
			{
				const uint32 R = Hash(Seed + 907u * (k + 1));
				// patches gather round a spot of the tile (swathes of long grass, a corner of flowers), not spread evenly
				const FVector2D Centre(0.2 + 0.6 * Rand01(Hash(Seed + 1301u)), 0.2 + 0.6 * Rand01(Hash(Seed + 1303u)));
				if (!Free(R, 0.07, 0.1, FVector2D(0, 0), P, 0.35, Centre)) { continue; }
				if (Land->GroundLevel(X + P.X, Y + P.Y) * Lu < 150.0) { continue; }      // the shore's sand strip stays bare
				const double Fl = FlowerAt(X + P.X, Y + P.Y), Lg = LongAt(X + P.X, Y + P.Y);
				const bool bFlowers = Rand01(Hash(R + 3)) < 0.06 + 0.9 * Fl;
				if (!bFlowers && Rand01(Hash(R + 4)) > 0.3 + 0.7 * Lg) { continue; }
				// flower patches of the drift's colour family (the land material's lift reads the same field): a white-led,
				// b yellow-led, c lilac and pink
				const double Fam = FlowerFamilyAt(X + P.X, Y + P.Y);
				const int32 V = bFlowers ? (Fam < 0.45 ? 0 : Fam < 0.72 ? 1 : 2) : int32(R % 3);
				Add((bFlowers ? MFlowers : MGrass) + V, X + P.X, Y + P.Y, Rand01(Hash(R + 1)) * 2.0 * PI, 0.75 + 0.8 * Rand01(Hash(R + 2)), true, R);
			}
			// reeds and rushes where a shore tile dips to the water, stones on its sand now and then
			if (T.shore && Shore > 0.0f)
			{
				int32 Placed = 0;
				const int32 Want = VNoise(X / 2.6 + 3.3, Y / 2.6, 53u) > 0.52 ? 8 : 4;
				for (int32 k = 0; k < 20 && Placed < Want; ++k)
				{
					const uint32 R = Hash(Seed + 1009u * (k + 1));
					const double U = 0.08 + 0.84 * Rand01(R), V = 0.08 + 0.84 * Rand01(Hash(R + 1));
					const double Lv = Land->GroundLevel(X + U, Y + V);
					if (Lv > 0.25 || Rand01(Hash(R + 2)) > 0.9 * Shore) { continue; }
					const int32 M = Rand01(Hash(R + 3)) < 0.6 ? MReeds + (R >> 4) % 2 : MRushes + (R >> 5) % 2;
					Add(M, X + U, Y + V, Rand01(Hash(R + 4)) * 2.0 * PI, 0.8 + 0.4 * Rand01(Hash(R + 5)), false, R, Lv * Lu);
					++Placed;
				}
				if (Small > 0.0f && Rand01(Hash(Seed + 1801u)) < 0.15 * Small)
				{
					const uint32 R = Hash(Seed + 1803u);
					const double U = 0.15 + 0.7 * Rand01(R), V = 0.15 + 0.7 * Rand01(Hash(R + 1));
					if (Land->GroundLevel(X + U, Y + V) < 0.3) { Add(MStones, X + U, Y + V, Turn(R), 1.2 + 0.6 * Rand01(Hash(R + 2)), true, R); }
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
			// flora-2: the plant materials with their flora.* tune overrides (shared dynamic instances)
			for (int32 i = 0; i < Comp->GetNumMaterials(); ++i)
			{
				UMaterialInterface* Mi = Comp->GetMaterial(i);
				UMaterialInterface* Fm = FloraMaterial(Mi);
				if (Fm != Mi) { Comp->SetMaterial(i, Fm); }
			}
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
			// flora-2: whether the trees (tree.distance_fields) and the rest of the cover (cover.distance_fields) feed the
			// distance-field lighting (Lumen's software tracing, distance-field shadows and AO); a measured knob
			const bool bTree = M < MGrass;
			if (Tune.F(bTree ? TEXT("tree.distance_fields") : TEXT("cover.distance_fields"), 1.0f) < 0.5f) { Comp->bAffectDistanceFieldLighting = false; }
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
