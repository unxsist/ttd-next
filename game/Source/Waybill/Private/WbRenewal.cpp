#include "WbRenewal.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbObjects.h"
#include "WbTerrain.h"
#include "WbTune.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Misc/FileHelper.h"

namespace
{
	enum EStage : int32 { Fenced = 0, Demolished = 1, Cleared = 2, Footings = 3, Rising = 4, Finishing = 6, Done = 7 };
	constexpr double Storey = 3.2;
}

void FWbRenewal::Init(AActor* InOwner)
{
	Owner = InOwner;
	StageSeconds = FMath::Max(double(FWbTune::Get().F(TEXT("renewal.stage_s"), 8.0f)), 0.5);
	// rail (chunks): the whole kit now, while the world loads: a site's first hoarding or crane mid-game would wait for
	// its mesh (a hitch).
	FWbAssets& Assets = FWbAssets::Get();
	int32 Loaded = 0;
	for (const TCHAR* Look : { TEXT("1900"), TEXT("1960") })
	{
		for (const TCHAR* What : { TEXT("hoarding"), TEXT("hoarding_gate"), TEXT("scaffold"), TEXT("crane"), TEXT("frame"), TEXT("machine") })
		{
			const FName Id(*FString::Printf(TEXT("prop_site_%s_%s_a"), What, Look));
			if (Assets.Find(Id) && Assets.LoadMesh(Id)) { ++Loaded; }
			if (const FWbAssetInfo* Info = Assets.Find(Id)) { for (const FWbAssetPart& Part : Info->Parts) { if (Assets.Find(Part.Mesh) && Assets.LoadMesh(Part.Mesh)) { ++Loaded; } } }
		}
		const FName Top(*FString::Printf(TEXT("prop_site_scaffold_%s_top_a"), Look));
		if (Assets.Find(Top) && Assets.LoadMesh(Top)) { ++Loaded; }
	}
	for (const TCHAR* Id : { TEXT("prop_site_rubble_a"), TEXT("prop_site_cleared_a") }) { if (Assets.Find(FName(Id)) && Assets.LoadMesh(FName(Id))) { ++Loaded; } }
	UE_LOG(LogWb, Display, TEXT("LogWb: renewal: %d meshes of the site kit loaded ahead"), Loaded);
}

void FWbRenewal::LoadScript(const FString& Path)
{
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *Path)) { UE_LOG(LogWb, Warning, TEXT("LogWb: renewal: script %s not found"), *Path); return; }
	for (const FString& Raw : Lines)
	{
		const FString Line = Raw.TrimStartAndEnd();
		if (Line.IsEmpty() || Line.StartsWith(TEXT("#"))) { continue; }
		TArray<FString> T;
		Line.ParseIntoArrayWS(T);
		if (T.Num() < 8 || T[1] != TEXT("renew")) { UE_LOG(LogWb, Warning, TEXT("LogWb: renewal: not understood: %s"), *Line); continue; }
		FScripted S;
		S.At = FCString::Atod(*T[0]);
		S.Site.Centre = FVector2D(FCString::Atod(*T[2]), FCString::Atod(*T[3]));
		S.Site.Old = T[4] == TEXT("-") ? NAME_None : FName(*T[4]);
		S.Site.New = FName(*T[5]);
		S.Site.TilesX = FMath::Max(1, FCString::Atoi(*T[6]));
		S.Site.TilesY = FMath::Max(1, FCString::Atoi(*T[7]));
		S.Site.Bearing = T.Num() > 8 ? FCString::Atod(*T[8]) : 180.0;
		Script.Add(S);
	}
	Script.Sort([](const FScripted& A, const FScripted& B) { return A.At < B.At; });
	UE_LOG(LogWb, Display, TEXT("LogWb: renewal: script %s: %d renewals, a stage every %.0f s"), *Path, Script.Num(), StageSeconds);
}

void FWbRenewal::Start(const FVector2D& Centre, int32 TilesX, int32 TilesY, FName Old, FName New, double Bearing, double GameSeconds)
{
	FSite S;
	S.Centre = Centre;
	S.TilesX = TilesX;
	S.TilesY = TilesY;
	S.Old = Old;
	S.New = New;
	S.Bearing = Bearing;
	S.Start = GameSeconds;
	if (const FWbAssetInfo* Info = FWbAssets::Get().Find(New); Info && Info->BoundsM.IsValid) { S.Height = FMath::Max(Info->BoundsM.Max.Z, 3.0); }
	Sites.Add(S);
}

void FWbRenewal::Lay(const FSite& Site, double T, double Ground, TArray<FPiece>& Out) const
{
	// The plot's frame: X across, Y deep, its front (-Y) toward the bearing; z = 0 on the ground at its middle.
	const double Yaw = FWbAssets::YawForBearing(Site.Bearing);
	const FQuat Rot(FRotator(0.0, Yaw, 0.0));
	const FVector Base = Wb::ToUE(Site.Centre.X, Site.Centre.Y, Ground);
	const auto Local = [&](double X, double Y, double Z) { return Base + Rot.RotateVector(FWbAssets::AssetToUE(FVector(X, Y, Z))); };
	const FString New = Site.New.ToString();
	int32 Year = 0;
	for (int32 i = 0; i + 4 < New.Len(); ++i) { if (New[i] == TEXT('_') && FChar::IsDigit(New[i + 1]) && FChar::IsDigit(New[i + 4])) { Year = FCString::Atoi(*New.Mid(i + 1, 4)); break; } }
	if (Site.Look >= 0) { Year = Site.Look > 0 ? 1960 : 1900; }   // rail (chunks): the simulation's era says
	const TCHAR* Look = Year >= 1950 ? TEXT("1960") : TEXT("1900");
	const auto Kit = [Look](const TCHAR* What)
	{
		// The kit's names: prop_site_<what>_<look>_a, and the scaffold's top lift prop_site_scaffold_<look>_top_a.
		if (FCString::Strcmp(What, TEXT("scaffold_top")) == 0) { return FName(*FString::Printf(TEXT("prop_site_scaffold_%s_top_a"), Look)); }
		return FName(*FString::Printf(TEXT("prop_site_%s_%s_a"), What, Look));
	};
	// A kit piece's size where its art exists (the frame's storey, the scaffold's bay), else the stand-in's.
	const auto ArtSize = [](FName Id, const FVector& Else)
	{
		const FWbAssetInfo* Info = FWbAssets::Get().Find(Id);
		return Info && Info->BoundsM.IsValid ? Info->BoundsM.GetSize() : Else;
	};
	// A piece: its kit id, where its origin goes in the plot's frame, its turn about Z (degrees, the asset's sense),
	// and the size of the box that stands in for it until the art exists.
	const auto Put = [&](FName Id, const FVector& At, double TurnDeg, const FVector& BoxSize, const FVector& Scale = FVector::OneVector)
	{
		FPiece P;
		P.Kit = Id;
		const FQuat Turn = Rot * FQuat(FVector::UpVector, FMath::DegreesToRadians(-TurnDeg));
		const bool bArt = FWbAssets::Get().Find(Id) != nullptr;
		// A stand-in box stands on its origin's ground: lift it by half its height.
		P.Xf = FTransform(Turn, Local(At.X, At.Y, At.Z + (bArt ? 0.0 : BoxSize.Z * 0.5)), bArt ? Scale : BoxSize);
		Out.Add(P);
	};
	const double HalfX = Site.TilesX * 4.0 - 0.3, HalfY = Site.TilesY * 4.0 - 0.3;
	const int32 Stage = FMath::FloorToInt32(T);
	const double InStage = T - Stage;
	if (Stage >= Done && Site.New.IsNone()) { return; }
	if (Stage >= Done)
	{
		// Done: the new building stands on its own (until the objects place it themselves, the site keeps drawing it).
		Put(Site.New, FVector::ZeroVector, 0.0, FVector(HalfX * 2.0, HalfY * 2.0, Site.Height));
		return;
	}

	// The hoarding round the plot, 2 m a panel, facing out; a gate in the front.
	if (Stage <= Finishing)
	{
		struct FEdge { FVector A, B; double Turn; };
		const FEdge Edges[4] = { { FVector(-HalfX, -HalfY, 0), FVector(HalfX, -HalfY, 0), 0.0 }, { FVector(HalfX, HalfY, 0), FVector(-HalfX, HalfY, 0), 180.0 },
			{ FVector(HalfX, -HalfY, 0), FVector(HalfX, HalfY, 0), 90.0 }, { FVector(-HalfX, HalfY, 0), FVector(-HalfX, -HalfY, 0), -90.0 } };
		Put(Kit(TEXT("hoarding_gate")), FVector(0, -HalfY, 0), 0.0, FVector(4.0, 0.12, 2.4));
		for (int32 E = 0; E < 4; ++E)
		{
			const double Len = FVector::Dist(Edges[E].A, Edges[E].B);
			const int32 N = FMath::Max(1, FMath::RoundToInt32(Len / 2.0));
			for (int32 i = 0; i < N; ++i)
			{
				const FVector At = FMath::Lerp(Edges[E].A, Edges[E].B, (i + 0.5) / N);
				if (E == 0 && FMath::Abs(At.X) < 2.0) { continue; }   // the gate's place
				Put(Kit(TEXT("hoarding")), At, Edges[E].Turn, FVector(Len / N, 0.1, 2.4));
			}
		}
	}
	// Scaffolding up a building's faces: bays 2 m wide, lifts 2 m high, to its height.
	const auto Scaffold = [&](double Height)
	{
		const double SX = HalfX - 0.8, SY = HalfY - 0.8;
		const FVector Bay = ArtSize(Kit(TEXT("scaffold")), FVector(2.0, 1.2, 2.0));
		const int32 Lifts = FMath::Max(1, FMath::CeilToInt32(Height / FMath::Max(Bay.Z, 1.0)));
		struct FFace { FVector A, B; double Turn; };
		const FFace Faces[4] = { { FVector(-SX, -SY, 0), FVector(SX, -SY, 0), 0.0 }, { FVector(SX, SY, 0), FVector(-SX, SY, 0), 180.0 },
			{ FVector(SX, -SY, 0), FVector(SX, SY, 0), 90.0 }, { FVector(-SX, SY, 0), FVector(-SX, -SY, 0), -90.0 } };
		for (const FFace& F : Faces)
		{
			const int32 Bays = FMath::Max(1, FMath::RoundToInt32(FVector::Dist(F.A, F.B) / FMath::Max(Bay.X, 1.0)));
			for (int32 b = 0; b < Bays; ++b)
			{
				const FVector At = FMath::Lerp(F.A, F.B, (b + 0.5) / Bays);
				for (int32 L = 0; L < Lifts; ++L)
				{
					const bool bTop = L == Lifts - 1;
					// The stand-in is the bay's boards and its outer standard: a slab and a post, not a solid box.
					Put(Kit(bTop ? TEXT("scaffold_top") : TEXT("scaffold")), At + FVector(0, 0, L * Bay.Z), F.Turn, FVector(2.0, 1.2, 0.08));
					if (FWbAssets::Get().Find(Kit(TEXT("scaffold"))) == nullptr) { Put(Kit(TEXT("scaffold")), At + FVector(0, 0, L * Bay.Z), F.Turn, FVector(0.06, 0.06, 2.0)); }
				}
			}
		}
	};
	switch (Stage)
	{
	case Fenced:
		Scaffold(9.0);
		break;
	case Demolished:
	{
		// The heap, carted away over the stage.
		const double Left = FMath::Lerp(1.0, 0.25, InStage);
		Put(FName(TEXT("prop_site_rubble_a")), FVector::ZeroVector, 0.0, FVector(HalfX * 1.4, HalfY * 1.4, 2.0 * Left), FVector(HalfX / 3.0, HalfY / 3.0, Left));
		// The machine at the heap, inside the gate, facing it.
		Put(Kit(TEXT("machine")), FVector(0.0, -HalfY + 3.0, 0.0), 180.0, FVector(3.0, 8.0, 3.5));
		break;
	}
	case Cleared:
	case Footings:
		for (int32 X = 0; X < Site.TilesX; ++X)
		{
			for (int32 Y = 0; Y < Site.TilesY; ++Y) { Put(FName(TEXT("prop_site_cleared_a")), FVector((X - (Site.TilesX - 1) * 0.5) * 8.0, (Y - (Site.TilesY - 1) * 0.5) * 8.0, 0.0), 0.0, FVector(8.0, 8.0, 0.05)); }
		}
		if (Stage == Footings) { Put(FName(TEXT("stand_in_slab")), FVector::ZeroVector, 0.0, FVector(HalfX * 2.0 - 2.0, HalfY * 2.0 - 2.0, FMath::Lerp(0.05, 0.4, InStage))); }
		break;
	default:
		break;
	}
	// A house (under 12 m) goes up in brick inside its scaffolding: no concrete frame, no crane. The scaffold climbs with
	// the walls (the house itself, rising), then stands round it while it is finished.
	const bool bSmall = Site.Height < 12.0 && !Site.New.IsNone();
	if (bSmall && (Stage == Rising || Stage == Rising + 1))
	{
		const double Rise = FMath::Clamp((T - Rising) / 2.0, 0.0, 1.0);
		Scaffold(FMath::Max(2.0, Site.Height * Rise + 1.0));
		Put(Site.New, FVector::ZeroVector, 0.0, FVector(HalfX * 2.0, HalfY * 2.0, Site.Height * FMath::Max(Rise, 0.1)), FVector(1.0, 1.0, FMath::Lerp(0.15, 1.0, Rise)));
	}
	// The frame rising storey by storey (stages 4 and 5), then the new building in scaffolding.
	if (!bSmall && (Stage == Rising || Stage == Rising + 1))
	{
		const double FloorH = ArtSize(Kit(TEXT("frame")), FVector(4.0, 4.0, Storey)).Z;
		const double Up = Site.Height * FMath::Clamp((T - Rising) / 2.0, 0.0, 1.0);
		const int32 Storeys = FMath::Max(1, FMath::CeilToInt32(Up / FloorH));
		const int32 BX = FMath::Max(1, FMath::RoundToInt32((HalfX * 2.0 - 2.0) / 4.0)), BY = FMath::Max(1, FMath::RoundToInt32((HalfY * 2.0 - 2.0) / 4.0));
		for (int32 S = 0; S < Storeys; ++S)
		{
			for (int32 X = 0; X < BX; ++X)
			{
				for (int32 Y = 0; Y < BY; ++Y)
				{
					const FVector At(((X + 0.5) / BX - 0.5) * (HalfX * 2.0 - 2.0), ((Y + 0.5) / BY - 0.5) * (HalfY * 2.0 - 2.0), S * FloorH);
					Put(Kit(TEXT("frame")), At, 0.0, FVector(4.0, 4.0, 0.25));
					if (FWbAssets::Get().Find(Kit(TEXT("frame"))) == nullptr) { Put(Kit(TEXT("frame")), At + FVector(-1.9, -1.9, 0.25), 0.0, FVector(0.3, 0.3, FloorH - 0.25)); }
				}
			}
		}
	}
	if (Stage == Finishing) { Scaffold(Site.Height); }
	if (Stage >= Finishing && !Site.New.IsNone()) { Put(Site.New, FVector::ZeroVector, 0.0, FVector(HalfX * 2.0, HalfY * 2.0, Site.Height)); }
	// The crane from the footings to the finishing, in the plot's front-left corner, its jib slewing.
	if (Stage >= Footings && Stage <= Finishing && !bSmall)
	{
		const bool bTower = Year >= 1950;
		const double Mast = bTower ? FMath::Max(Site.Height + 12.0, 30.0) : 15.0;
		const FVector Corner(-HalfX + 2.0, -HalfY + 2.0, 0.0);
		const FName Crane = Kit(TEXT("crane"));
		Put(Crane, Corner, 0.0, FVector(1.6, 1.6, Mast));
		if (const FWbAssetInfo* CraneInfo = FWbAssets::Get().Find(Crane))
		{
			// The jib (a rotor about Z in the kit) slews to and fro over the plot.
			const double Slew = 40.0 * FMath::Sin(Clock * 0.11) + 3.0 * Clock;   // by the game's clock: a stage lasts days
			for (const FWbAssetPart& Part : CraneInfo->Parts) { if (Part.Kind == TEXT("rotor")) { Put(Part.Mesh, Corner + Part.At, Slew, FVector(1.0, 1.0, 1.0)); } }
		}
		else
		{
			const double Slew = 40.0 * FMath::Sin(Clock * 0.11) + 3.0 * Clock;
			const double Jib = bTower ? 30.0 : 12.0;
			const double A = FMath::DegreesToRadians(Slew);
			Put(Crane, Corner + FVector(FMath::Cos(A) * Jib * 0.35, FMath::Sin(A) * Jib * 0.35, Mast), -Slew, FVector(Jib, 1.0, 1.0));
		}
	}
}

void FWbRenewal::SetCoreSites(TArray<FCoreSite>&& InSites)
{
	CoreSites = MoveTemp(InSites);
	// Logged when a site begins, ends or moves to another stage.
	uint64 Digest = 1469598103934665603ull;
	int32 ByStage[8] = {};
	for (const FCoreSite& S : CoreSites)
	{
		const int32 Stage = FMath::Clamp(FMath::FloorToInt32(S.T), 0, 7);
		Digest = (Digest ^ (S.Key * 8 + uint64(Stage))) * 1099511628211ull;
		++ByStage[Stage];
	}
	if (Digest != CoreSeen)
	{
		CoreSeen = Digest;
		UE_LOG(LogWb, Display, TEXT("LogWb: renewal: %d sites of the simulation: %d fenced, %d coming down, %d cleared, %d on footings, %d rising, %d being finished"),
			CoreSites.Num(), ByStage[0], ByStage[1], ByStage[2], ByStage[3], ByStage[4] + ByStage[5], ByStage[6]);
	}
}

void FWbRenewal::Update(double GameSeconds, const AWbTerrain* Terrain)
{
	if (!Owner) { return; }
	Clock = GameSeconds;   // rail (chunks)
	while (Script.IsValidIndex(ScriptNext) && Script[ScriptNext].At <= GameSeconds)
	{
		const FSite& S = Script[ScriptNext].Site;
		Start(S.Centre, S.TilesX, S.TilesY, S.Old, S.New, S.Bearing, GameSeconds);
		UE_LOG(LogWb, Display, TEXT("LogWb: renewal: a site at (%.0f, %.0f): %s becomes %s"), S.Centre.X, S.Centre.Y, S.Old.IsNone() ? TEXT("whatever stands there") : *S.Old.ToString(), *S.New.ToString());
		++ScriptNext;
	}
	// perf-cpu: the sites are laid again a few times a second (renewal.every_s, 0.25 s: the scaffold's rise and the crane
	// move slowly), and only those within renewal.range_m of the camera (3,000 m: a 32 km region has hundreds at once,
	// all re-laid and re-sent to the renderer every frame before: 20 ms a frame on the 1935 region).
	const int32 SiteCount = Sites.Num() + CoreSites.Num();
	if (GameSeconds - LaidAt < FWbTune::Get().F(TEXT("renewal.every_s"), 0.25f) && GameSeconds >= LaidAt && SiteCount == LaidSites) { return; }
	LaidAt = GameSeconds;
	LaidSites = SiteCount;
	FVector2D Cam(0.0, 0.0);
	bool bCam = false;
	if (const APlayerController* PC = Owner->GetWorld() ? Owner->GetWorld()->GetFirstPlayerController() : nullptr; PC && PC->PlayerCameraManager)
	{
		const FVector M = Wb::ToMap(PC->PlayerCameraManager->GetCameraLocation());   // (the sites are laid at Wb::ToUE of their map metres)
		Cam = FVector2D(M.X, M.Y);
		bCam = true;
	}
	const double Range = FWbTune::Get().F(TEXT("renewal.range_m"), 3000.0f);
	const auto Near = [&](const FVector2D& P) { return !bCam || FVector2D::DistSquared(P, Cam) < Range * Range; };
	for (TPair<FName, FDrawn>& D : Drawn) { D.Value.Xf.Reset(); }
	TArray<FPiece> Pieces;
	for (FSite& Site : Sites)
	{
		const double T = (GameSeconds - Site.Start) / StageSeconds;
		const int32 Stage = FMath::FloorToInt32(T);
		if (Stage != Site.Stage)
		{
			Site.Stage = Stage;
			UE_LOG(LogWb, Display, TEXT("LogWb: renewal: the site at (%.0f, %.0f) is %s"), Site.Centre.X, Site.Centre.Y,
				Stage <= 0 ? TEXT("fenced") : Stage == 1 ? TEXT("being demolished") : Stage == 2 ? TEXT("cleared") : Stage == 3 ? TEXT("on its footings") : Stage <= 5 ? TEXT("rising") : Stage == 6 ? TEXT("being finished") : TEXT("done"));
		}
		if (T >= Demolished && !Site.bOldGone)
		{
			// The old building comes down: whatever stands on the plot (or only the named building) goes from sight.
			Site.bOldGone = true;
			if (AWbObjects* Objects = AWbObjects::Get(Owner))
			{
				const FVector2D Half(Site.TilesX * 4.0, Site.TilesY * 4.0);
				const FName Old = Site.Old;
				const int32 Gone = Objects->HideWhere(FBox2D(Site.Centre - Half, Site.Centre + Half), [Old](FName Asset, const FVector2D&, float) { return Old.IsNone() ? !Asset.ToString().StartsWith(TEXT("tree_")) : Asset == Old; });
				UE_LOG(LogWb, Display, TEXT("LogWb: renewal: %d pieces of the old building taken down"), Gone);
			}
		}
		if (!Near(Site.Centre)) { continue; }
		const double Ground = Terrain ? Terrain->HeightAt(Site.Centre.X, Site.Centre.Y) : 0.0;
		Lay(Site, FMath::Max(T, 0.0), Ground, Pieces);
	}
	// rail (chunks): the simulation's sites. Their old buildings stand until the demolition begins, and are then taken
	// away by the objects, as the new building is put up there when the simulation has finished it.
	for (const FCoreSite& C : CoreSites)
	{
		if (!Near(C.Centre)) { continue; }
		FSite Site;
		Site.Centre = C.Centre;
		Site.TilesX = C.TilesX;
		Site.TilesY = C.TilesY;
		Site.New = C.New;
		Site.Bearing = C.Bearing;
		Site.bOldGone = true;
		Site.Look = C.bLate ? 1 : 0;
		if (const FWbAssetInfo* Info = C.New.IsNone() ? nullptr : FWbAssets::Get().Find(C.New); Info && Info->BoundsM.IsValid) { Site.Height = FMath::Max(Info->BoundsM.Max.Z, 3.0); }
		const double Ground = Terrain ? Terrain->HeightAt(C.Centre.X, C.Centre.Y) : 0.0;
		Lay(Site, FMath::Max(C.T, 0.0), Ground, Pieces);
	}
	FWbAssets& Assets = FWbAssets::Get();
	static UStaticMesh* Cube = nullptr;
	if (!Cube) { Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")); if (Cube) { Cube->AddToRoot(); } }
	for (const FPiece& P : Pieces)
	{
		const bool bArt = Assets.Find(P.Kit) != nullptr;
		Drawn.FindOrAdd(bArt ? P.Kit : FName(*(TEXT("box:") + P.Kit.ToString()))).Xf.Add(P.Xf);
	}
	for (TPair<FName, FDrawn>& Pair : Drawn)
	{
		FDrawn& D = Pair.Value;
		UInstancedStaticMeshComponent* C = D.Component.Get();
		if (!C && D.Xf.Num() == 0) { continue; }
		if (!C)
		{
			const FString Key = Pair.Key.ToString();
			UStaticMesh* Mesh = Key.StartsWith(TEXT("box:")) ? Cube : Assets.LoadMesh(Pair.Key);
			if (!Mesh) { continue; }
			C = NewObject<UInstancedStaticMeshComponent>(Owner);
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(Mesh);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCanEverAffectNavigation(false);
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
	}
}
