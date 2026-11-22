// The first sixty seconds: the warm-up behind the loading screen, the first view, the frame log (see WbWarmup.h).
#include "WbWarmup.h"
#include "WbAssets.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTune.h"
#include "Ui/WbUiCore.h"
#include "Ui/WbUiLang.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "PipelineStateCache.h"
#include "RHI.h"
#include "RenderTimer.h"
#include "ProceduralMeshComponent.h"

namespace
{
	/** What the loading line says while a mesh of this name is being prepared. */
	const TCHAR* StatusFor(const FString& N)
	{
		if (N.Contains(TEXT("tree")) || N.Contains(TEXT("flora")) || N.Contains(TEXT("bush")) || N.Contains(TEXT("grass")) || N.Contains(TEXT("fern")) || N.Contains(TEXT("reed")) || N.Contains(TEXT("flower")) || N.Contains(TEXT("plant")) || N.Contains(TEXT("leaf"))) { return TEXT("Planting the woods"); }
		if (N.Contains(TEXT("house")) || N.Contains(TEXT("town")) || N.Contains(TEXT("road")) || N.Contains(TEXT("church")) || N.Contains(TEXT("farm")) || N.Contains(TEXT("prop"))) { return TEXT("Building the towns"); }
		if (N.Contains(TEXT("track")) || N.Contains(TEXT("rail")) || N.Contains(TEXT("bridge")) || N.Contains(TEXT("tunnel")) || N.Contains(TEXT("station")) || N.Contains(TEXT("depot")) || N.Contains(TEXT("signal")) || N.Contains(TEXT("crossing"))) { return TEXT("Laying the track"); }
		if (N.Contains(TEXT("loco")) || N.Contains(TEXT("engine")) || N.Contains(TEXT("wagon")) || N.Contains(TEXT("coach")) || N.Contains(TEXT("veh")) || N.Contains(TEXT("train")) || N.Contains(TEXT("steam")) || N.Contains(TEXT("fx"))) { return TEXT("Firing up the engines"); }
		if (N.Contains(TEXT("rock")) || N.Contains(TEXT("stone")) || N.Contains(TEXT("shore")) || N.Contains(TEXT("water")) || N.Contains(TEXT("river"))) { return TEXT("Filling the rivers"); }
		if (N.Contains(TEXT("life")) || N.Contains(TEXT("bird")) || N.Contains(TEXT("gull")) || N.Contains(TEXT("person")) || N.Contains(TEXT("cow")) || N.Contains(TEXT("sheep"))) { return TEXT("Waking the countryside"); }
		return TEXT("Shaping the land");
	}
}

AWbWarmup::AWbWarmup()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

bool AWbWarmup::Enabled()
{
	return !FParse::Param(FCommandLine::Get(), TEXT("nowarmup")) && FWbTune::Get().F(TEXT("warmup.on"), 1.0f) > 0.5f;
}

void AWbWarmup::Init(UWbGame* InGame)
{
	Game = InGame;
	bLog = FParse::Param(FCommandLine::Get(), TEXT("wbframes"));
	if (UMaterialInterface* Ghost = Game->Assets().GhostMaterial())
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Ghost, this);
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.8f, 0.96f, 1.0f));
		M->SetScalarParameterValue(TEXT("Opacity"), 0.6f);
		GhostMid = M;
	}
}

UTexture2D* AWbWarmup::Picture()
{
	if (!bPictureTried)
	{
		bPictureTried = true;
		PictureTex = FImageUtils::ImportFileAsTexture2D(FWbUiTheme::Dir() / TEXT("loading.jpg"));
		UE_LOG(LogWb, Display, TEXT("LogWb: loading picture: %s"), PictureTex ? TEXT("ok") : TEXT("missing"));
	}
	return PictureTex;
}

// ------------------------------------------------------------------------------------------------ the best place

void AWbWarmup::FindBestPlace()
{
	const wbg::Core& C = Game->Core();
	const int32 Mw = C.width(), Mh = C.height();
	// Without towns: where the game placed the camera after making the map (its own varied-land pick).
	if (AWbCameraRig* Rig = Game->GetRig())
	{
		const FVector F = Rig->GetView().Focus;
		Best = FVector2D(F.X / Wb::TileUU, -F.Y / Wb::TileUU);
	}
	BestYawDeg = -45.0;
	const std::vector<wbg::Town> Towns = C.towns();
	const wbg::Town* Big = nullptr;
	for (const wbg::Town& T : Towns) { if (!Big || T.houses > Big->houses) { Big = &T; } }
	if (!Big) { return; }
	// The largest town, moved a little toward the water or woods next to it, so the view holds both; the camera
	// turned so the water or woods lie beyond the town (seen across it).
	const FVector2D Town(Big->cx + 0.5, Big->cy + 0.5);
	FVector2D Pull(0, 0);
	double Weight = 0.0;
	for (int32 Y = int32(Town.Y) - 14; Y <= int32(Town.Y) + 14; ++Y)
	{
		for (int32 X = int32(Town.X) - 18; X <= int32(Town.X) + 18; ++X)
		{
			if (X < 0 || Y < 0 || X >= Mw || Y >= Mh) { continue; }
			const wbg::Tile T = C.tile(X, Y);
			const double W = T.water ? 1.6 : T.trees >= 2 ? 0.6 : 0.0;
			if (W <= 0.0) { continue; }
			Pull += FVector2D(X + 0.5 - Town.X, Y + 0.5 - Town.Y) * W;
			Weight += W;
		}
	}
	Best = Town;
	if (Weight > 0.0)
	{
		const FVector2D Dir = Pull / Weight;
		Best = Town + Dir.GetClampedToMaxSize(6.0) * 0.6;
		if (Dir.Size() > 0.5)
		{
			// Unreal yaw of the view direction: tiles x is Unreal +X, tiles y is Unreal -Y.
			const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, Dir.X));
			BestYawDeg = FMath::RoundToDouble(Yaw / 15.0) * 15.0;
		}
	}
	Best.X = FMath::Clamp(Best.X, 10.0, Mw - 10.0);
	Best.Y = FMath::Clamp(Best.Y, 10.0, Mh - 10.0);
	UE_LOG(LogWb, Display, TEXT("LogWb: first view: %s (%d houses) at %.1f,%.1f, yaw %.0f"), UTF8_TO_TCHAR(Big->name.c_str()), Big->houses, Best.X, Best.Y, BestYawDeg);
}

void AWbWarmup::PlaceTitle()
{
	if (AWbCameraRig* Rig = Game->GetRig()) { Rig->Place(Best, BestYawDeg + 25.0, FWbTune::Get().F(TEXT("first.title_tiles"), 28.0f)); }
}

void AWbWarmup::StartEase()
{
	EaseTo = FWbTune::Get().F(TEXT("cam.start_tiles"), 40.0f);
	AWbCameraRig* Rig = Game->GetRig();
	EaseFrom = Rig ? Rig->TilesAcross() : EaseTo * 2.0;     // from where the camera is (the title's view, or a new map's wide one)
	EaseT = 0.0f;
}

void AWbWarmup::BeginFirstView()
{
	FindBestPlace();
	if (AWbCameraRig* Rig = Game->GetRig()) { Rig->Place(Best, BestYawDeg, FWbTune::Get().F(TEXT("cam.start_tiles"), 40.0f) * 2.0); }
	StartEase();
}

void AWbWarmup::SkipToControl()
{
	Stage = EStage::Idle;
	Fade = 0.0f;
	bControl = true;
	ControlAt = FPlatformTime::Seconds();
}

// ------------------------------------------------------------------------------------------------ the loading screen's work

void AWbWarmup::Begin(uint64 NewSeed, bool bThenPlay)
{
	SeedToMake = NewSeed;
	bPlayAfter = bThenPlay;
	Stage = EStage::Show;
	StageFrames = 0;
	StartedAt = StageAt = FPlatformTime::Seconds();
	Progress = Shown = 0.0f;
	Fade = 1.0f;
	EaseT = -1.0f;
	bControl = false;
	Status(NewSeed ? TEXT("Making the map") : TEXT("Shaping the land"));
}

int32 AWbWarmup::Pending() const
{
	return int32(PipelineStateCache::NumActivePrecacheRequests());
}

void AWbWarmup::Clear()
{
	for (UPrimitiveComponent* C : Warm) { if (C) { C->DestroyComponent(); } }
	Warm.Reset();
}

void AWbWarmup::SpawnBatch()
{
	AWbCameraRig* Rig = Game->GetRig();
	AWbLand* Land = Game->GetLand();
	if (!Rig || !Land) { return; }
	// A grid of cells over the middle of the view: each mesh as the game draws it (instanced) and as a preview ghost.
	const int32 Cols = 22;
	const int32 Per = 14;          // meshes a frame: loading them is the slow part
	const double Cell = Wb::TileUU * 1.1;     // the ghost sits a third of a cell beside the mesh
	const FVector2D Origin = Best - FVector2D(Cols * 0.55, 8.0);
	for (int32 n = 0; n < Per && SpawnAt < ToSpawn.Num(); ++n, ++SpawnAt)
	{
		const FName Name = ToSpawn[SpawnAt];
		Status(StatusFor(Name.ToString()));
		UStaticMesh* Mesh = Game->Assets().Mesh(Name);
		if (!Mesh) { continue; }
		const int32 Cx = SpawnAt % Cols, Cy = SpawnAt / Cols;
		const double Tx = Origin.X + Cx * 1.1, Ty = Origin.Y + Cy * 1.1;
		const double Z = Land->SurfaceLevel(Tx, Ty) * Wb::LevelUU + 40.0;
		const FTransform Xf(FRotator(0, 30.0 * (SpawnAt % 7), 0), FVector(Tx * Wb::TileUU, -Ty * Wb::TileUU, Z));
		for (int32 Ghost = 0; Ghost < 2; ++Ghost)
		{
			if (Ghost && !GhostMid) { continue; }
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
			C->SetupAttachment(RootComponent);
			C->SetStaticMesh(Mesh);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetMobility(EComponentMobility::Movable);
			C->SetCastShadow(!Ghost);
			C->NumCustomDataFloats = 1;
			if (Ghost)
			{
				C->bDisallowNanite = true;
				for (int32 i = 0; i < FMath::Max(1, C->GetNumMaterials()); ++i) { C->SetMaterial(i, GhostMid); }
				C->SetTranslucentSortPriority(10);
			}
			C->RegisterComponent();
			C->AddInstance(Ghost ? FTransform(Xf.GetRotation(), Xf.GetLocation() + FVector(Cell * 0.3, 0, 60), Xf.GetScale3D()) : Xf, true);
			Warm.Add(C);
		}
	}
}

bool AWbWarmup::TickWarm(float Dt)
{
	// ---- the frame log: every frame after control is handed over ----
	if (bControl && (bLog || Game->GetScript()))
	{
		const float Ms = Dt * 1000.0f;
		// the threads' times are the previous frame's (as stat unit shows them)
		Frames.Add({ Ms, float(FPlatformTime::Seconds() - ControlAt), Phase, float(FPlatformTime::ToMilliseconds(GGameThreadTime)), float(FPlatformTime::ToMilliseconds(GRenderThreadTime)),
			float(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0))) });
		if (Ms > 16.7f) { ++TotalOver; }
	}
	// ---- the first view's ease ----
	if (EaseT >= 0.0f && Stage == EStage::Idle)
	{
		EaseT += Dt;
		const float Dur = FWbTune::Get().F(TEXT("first.ease_s"), 2.2f);
		const float A = FMath::Clamp(EaseT / Dur, 0.0f, 1.0f);
		const float S = 1.0f - FMath::Pow(1.0f - A, 3.0f);     // ease out
		if (AWbCameraRig* Rig = Game->GetRig())
		{
			const FVector F = Rig->GetView().Focus;
			Rig->Place(FVector2D(F.X / Wb::TileUU, -F.Y / Wb::TileUU), Rig->GetView().Yaw, FMath::Lerp(EaseFrom, EaseTo, double(S)));
		}
		if (A >= 1.0f) { EaseT = -1.0f; }
	}
	if (Stage == EStage::Idle) { Fade = FMath::Max(0.0f, Fade - Dt * 2.5f); return false; }
	Shown = FMath::Min(Progress, Shown + FMath::Max(0.02f, (Progress - Shown) * 0.25f) * FMath::Min(Dt * 30.0f, 3.0f));

	++StageFrames;
	const double Now = FPlatformTime::Seconds();
	auto Next = [&](EStage S) { Stage = S; StageFrames = 0; StageAt = Now; };
	switch (Stage)
	{
	case EStage::Show:
		// Two frames with the loading screen up before the slow work, so the window never shows a half-made world.
		if (StageFrames >= 2) { Next(SeedToMake ? EStage::MakeMap : EStage::Spawn); }
		if (Stage == EStage::Spawn || Stage == EStage::MakeMap) { Progress = 0.05f; }
		break;
	case EStage::MakeMap:
		Game->NewMap(SeedToMake);
		SeedToMake = 0;
		Progress = 0.25f;
		Next(EStage::Spawn);
		break;
	case EStage::Spawn:
		if (StageFrames == 1)
		{
			FindBestPlace();
			if (AWbCameraRig* Rig = Game->GetRig()) { Rig->Place(Best, BestYawDeg, 40.0); }
			ToSpawn.Reset();
			SpawnAt = 0;
			if (Enabled() && Warm.Num() == 0 && !bWarmedOnce)
			{
				for (const TPair<FName, FSoftObjectPath>& KV : Game->Assets().ArtMeshPaths()) { ToSpawn.Add(KV.Key); }
				ToSpawn.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
				// The steam as the trains draw it, and the four plain materials on a procedural mesh (land, water, the
				// lit stand-ins, the ghost on the land) as the land, the life and the previews draw them.
				if (UNiagaraSystem* Steam = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Tiles/Fx/NS_Steam.NS_Steam"), nullptr, LOAD_NoWarn | LOAD_Quiet))
				{
					UNiagaraComponent* Fx = NewObject<UNiagaraComponent>(this);
					Fx->SetupAttachment(RootComponent);
					Fx->SetAsset(Steam);
					Fx->RegisterComponent();
					Fx->SetWorldLocation(Wb::ToUE(Best.X, Best.Y, Game->GetLand()->SurfaceLevel(Best.X, Best.Y) + 0.3));
					Fx->Activate(true);
					Warm.Add(Fx);
				}
				UProceduralMeshComponent* P = NewObject<UProceduralMeshComponent>(this);
				P->SetupAttachment(RootComponent);
				P->RegisterComponent();
				const FWbAssets& A = Game->Assets();
				UMaterialInterface* Mats[] = { A.LandMaterial(), A.WaterMaterial(), A.LitMaterial(), GhostMid.Get() };
				for (int32 i = 0; i < 4; ++i)
				{
					const FVector O = Wb::ToUE(Best.X - 4.0 + i * 2.0, Best.Y + 6.0, Game->GetLand()->SurfaceLevel(Best.X, Best.Y) + 0.2);
					TArray<FVector> V = { O, O + FVector(Wb::TileUU, 0, 0), O + FVector(Wb::TileUU, -Wb::TileUU, 0), O + FVector(0, -Wb::TileUU, 0) };
					TArray<int32> I = { 0, 2, 1, 0, 3, 2 };
					TArray<FVector> N = { FVector::UpVector, FVector::UpVector, FVector::UpVector, FVector::UpVector };
					TArray<FVector2D> Uv = { FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1) };
					TArray<FLinearColor> Col = { FLinearColor::White, FLinearColor::White, FLinearColor::White, FLinearColor::White };
					P->CreateMeshSection_LinearColor(i, V, I, N, Uv, Col, TArray<FProcMeshTangent>(), false);
					if (Mats[i]) { P->SetMaterial(i, Mats[i]); }
				}
				Warm.Add(P);
			}
		}
		SpawnBatch();
		Progress = 0.25f + 0.45f * (ToSpawn.Num() ? float(SpawnAt) / ToSpawn.Num() : 1.0f);
		if (SpawnAt >= ToSpawn.Num()) { Next(EStage::Settle); }
		break;
	case EStage::Settle:
	{
		// Everything drawn at least a few frames, and the engine's precache queue empty.
		const int32 Left = Pending();
		Status(TEXT("Preparing the view"));
		Progress = FMath::Max(Progress, 0.70f + 0.12f * FMath::Clamp(float(Now - StageAt) / 6.0f, 0.0f, 1.0f));
		if ((StageFrames >= 6 && Left == 0) || Now - StageAt > 45.0)
		{
			UE_LOG(LogWb, Display, TEXT("LogWb: warm-up: %d meshes drawn, precache settled in %.1f s (%d left)"), ToSpawn.Num(), Now - StageAt, Left);
			if (ToSpawn.Num()) { bWarmedOnce = true; }
			Clear();
			// The tour: the places the player will see first, near and far.
			TourViews.Reset();
			const wbg::Core& C = Game->Core();
			const double Mw = C.width(), Mh = C.height();
			TourViews.Add(FVector4(Best.X, Best.Y, BestYawDeg, 12.0));
			TourViews.Add(FVector4(Best.X, Best.Y, BestYawDeg + 90.0, 24.0));
			for (const wbg::Town& T : C.towns()) { if (TourViews.Num() < 9) { TourViews.Add(FVector4(T.cx + 0.5, T.cy + 0.5, -45.0, 20.0)); } }
			// the map's quarters from halfway out, then the whole map from the four sides
			for (int32 q = 0; q < 4; ++q) { TourViews.Add(FVector4(Mw * (q % 2 ? 0.72 : 0.28), Mh * (q / 2 ? 0.72 : 0.28), -45.0 + 90.0 * q, 64.0)); }
			// close, then out to the whole map, as a player zooms out (the first whole-map look after a close one cost
			// 20-38 ms frames when only the whole map was toured)
			for (int32 q = 0; q < 4; ++q)
			{
				TourViews.Add(FVector4(Best.X, Best.Y, -45.0 + 90.0 * q, 24.0));
				TourViews.Add(FVector4(Mw * 0.5, Mh * 0.5, -45.0 + 90.0 * q, 128.0));
			}
			// where the player starts: the first view and the title's
			TourViews.Add(FVector4(Best.X, Best.Y, BestYawDeg, 80.0));
			TourViews.Add(FVector4(Best.X, Best.Y, BestYawDeg, 40.0));
			TourViews.Add(FVector4(Best.X, Best.Y, BestYawDeg + 25.0, 28.0));
			TourAt = 0;
			Next(EStage::Tour);
		}
		break;
	}
	case EStage::Tour:
	{
		Status(TEXT("Lighting the sky"));
		// Each view stays until its frames are quick again: what a place costs the first time it is seen (measured:
		// render-thread frames of 20-40 ms on the first look at the whole map, none on the second) is paid here.
		// At least 8 frames, then 4 quick ones in a row, at most 90 frames a view.
		if (StageFrames == 1) { TourAt = 0; ViewFrames = 0; QuickRun = 0; TourMinMs = 1000.0f; }
		if (TourAt < TourViews.Num())
		{
			if (ViewFrames == 0)
			{
				const FVector4& V = TourViews[TourAt];
				if (AWbCameraRig* Rig = Game->GetRig()) { Rig->Place(FVector2D(V.X, V.Y), V.Z, V.W); }
				QuickRun = 0;
			}
			++ViewFrames;
			// quick: near the quickest frame of the tour so far (a capped or slower machine has its own pace)
			const float Ms = Dt * 1000.0f;
			TourMinMs = FMath::Min(TourMinMs, Ms);
			QuickRun = ViewFrames > 2 && Ms < FMath::Max(13.0f, TourMinMs * 1.35f + 2.0f) ? QuickRun + 1 : 0;
			const int32 MinFrames = TourViews[TourAt].W >= 60.0 ? 30 : 8;     // wide views longer: more comes into sight
			if ((ViewFrames >= MinFrames && QuickRun >= 4) || ViewFrames >= 120) { ++TourAt; ViewFrames = 0; }
		}
		Progress = 0.82f + 0.15f * FMath::Clamp(float(TourAt) / FMath::Max(1, TourViews.Num()), 0.0f, 1.0f);
		if (TourAt >= TourViews.Num() && (Pending() == 0 || Now - StageAt > 30.0))
		{
			UE_LOG(LogWb, Display, TEXT("LogWb: warm-up: %d views toured in %.1f s"), TourViews.Num(), Now - StageAt);
			Next(EStage::Final);
		}
		break;
	}
	case EStage::Final:
		Progress = 1.0f;
		// The camera where the player starts: the title view behind the menu, or the first view easing in.
		if (StageFrames == 1)
		{
			if (Game->GetScript()) { if (AWbCameraRig* Rig = Game->GetRig()) { Rig->Place(Best, BestYawDeg, FWbTune::Get().F(TEXT("cam.start_tiles"), 40.0f)); } }
			else if (Game->GetScreen() == EWbScreen::Menu && !Game->InGame() && !bPlayAfter) { PlaceTitle(); }
			else if (AWbCameraRig* Rig = Game->GetRig()) { Rig->Place(Best, BestYawDeg, FWbTune::Get().F(TEXT("cam.start_tiles"), 40.0f) * 2.0); }
		}
		if (StageFrames >= 4)
		{
			UE_LOG(LogWb, Display, TEXT("LogWb: loading screen: %.1f s (warm-up %s)"), Now - StartedAt, Enabled() ? TEXT("on") : TEXT("off"));
			Stage = EStage::Idle;
			if (Game->GetScript()) { Fade = 0.0f; }
			if (bPlayAfter) { bPlayAfter = false; Game->EnterGame(); }
			if (Game->InGame() && !Game->GetScript()) { StartEase(); }
			bControl = true;
			ControlAt = FPlatformTime::Seconds();
		}
		break;
	default:
		break;
	}
	return true;
}

// ------------------------------------------------------------------------------------------------ the frame log

void AWbWarmup::WriteFrames(const FString& Name)
{
	TArray<float> Ms;
	FString Csv = TEXT("t_s,ms,phase,game_ms,render_ms,gpu_ms\n");
	for (const FFrame& F : Frames) { Ms.Add(F.Ms); Csv += FString::Printf(TEXT("%.3f,%.2f,%s,%.2f,%.2f,%.2f\n"), F.At, F.Ms, *F.Phase, F.Game, F.Render, F.Gpu); }
	Ms.Sort();
	float Sum = 0.0f;
	for (float X : Ms) { Sum += X; }
	// 1 % low: the average frame rate of the slowest 1 % of frames.
	const int32 N1 = FMath::Max(1, Ms.Num() / 100);
	float Slow = 0.0f;
	for (int32 i = 0; i < N1 && i < Ms.Num(); ++i) { Slow += Ms[Ms.Num() - 1 - i]; }
	const float Low1 = Ms.Num() ? 1000.0f / (Slow / N1) : 0.0f;
	int32 Over = 0, Over25 = 0;
	for (float X : Ms) { Over += X > 16.7f ? 1 : 0; Over25 += X > 25.0f ? 1 : 0; }
	FString Worst;
	{
		TArray<FFrame> ByMs = Frames;
		ByMs.Sort([](const FFrame& A, const FFrame& B) { return A.Ms > B.Ms; });
		for (int32 i = 0; i < 8 && i < ByMs.Num(); ++i) { Worst += FString::Printf(TEXT(" %.1fms@%.1fs[%s]"), ByMs[i].Ms, ByMs[i].At, *ByMs[i].Phase); }
	}
	const FString Line = FString::Printf(TEXT("frames %s: %d frames, %.1f fps average, 1%% low %.1f fps, max %.1f ms, %d over 16.7 ms, %d over 25 ms; worst:%s"),
		*Name, Ms.Num(), Ms.Num() ? 1000.0f * Ms.Num() / Sum : 0.0f, Low1, Ms.Num() ? Ms.Last() : 0.0f, Over, Over25, *Worst);
	UE_LOG(LogWb, Display, TEXT("LogWb: %s"), *Line);
	FFileHelper::SaveStringToFile(Csv, *(Wb::OutDir() / TEXT("ui") / FString::Printf(TEXT("frames_%s.csv"), *Name)));
	FFileHelper::SaveStringToFile(Line + TEXT("\n"), *(Wb::OutDir() / TEXT("ui") / TEXT("frames.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	Frames.Reset();
}
