// The first sixty seconds: the warm-up behind the loading screen, the first view, the frame log (see WbWarmup.h).
#include "WbWarmup.h"
#include "WbChain.h"     // 2a: FrameCamp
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
#include "HAL/IConsoleManager.h"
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
	/** The demo railway's best places (the notes of step demo-railway, "Camera places"; tiles x y, the view's yaw, tiles
	 *  across). The first is the title's first view. Caption: a short line under the title (English; nl_title.txt). */
	struct FDemoPlace { const TCHAR* Caption; double X, Y, Yaw, Tiles; };
	const FDemoPlace DemoPlaces[] = {
		{ TEXT("The junction"), 79.0, 53.0, -135.0, 30.0 },
		{ TEXT("The terminus"), 73.0, 51.5, -160.0, 24.0 },
		{ TEXT("The lake bridge"), 60.5, 65.0, 180.0, 30.0 },
		{ TEXT("The passing loop"), 61.0, 81.0, -165.0, 22.0 },
		{ TEXT("The through station"), 89.5, 62.0, -90.0, 24.0 },
		{ TEXT("The other terminus"), 111.5, 71.0, -45.0, 24.0 },
	};
	const int32 NumDemoPlaces = UE_ARRAY_COUNT(DemoPlaces);
	const int32 BridgePlace = 2;

	double Smooth(double A) { A = FMath::Clamp(A, 0.0, 1.0); return A * A * (3.0 - 2.0 * A); }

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
	// fix-2a, for proving the loading fix from SSH: -wbwarmold tours with the old rule (quick against the quickest frame,
	// 4 in a row, at most 120 frames a view, no time box); -wbcap=N caps the frame rate at N (t.MaxFPS, and a sleep on
	// the game thread when the offscreen run ignores it)
	bOldRule = FParse::Param(FCommandLine::Get(), TEXT("wbwarmold"));
	FParse::Value(FCommandLine::Get(), TEXT("wbcap="), CapFps);
	if (CapFps > 0.0f)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"))) { V->Set(CapFps, ECVF_SetByCommandline); }
		UE_LOG(LogWb, Display, TEXT("LogWb: warm-up: frame capped at %.0f fps (-wbcap)%s"), CapFps, bOldRule ? TEXT(", the old rule (-wbwarmold)") : TEXT(""));
	}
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
	// The demo railway: its busiest corner (Norria's throat and the junction), seen from the south-east.
	if (Game->IsDemo())
	{
		Best = FVector2D(DemoPlaces[0].X, DemoPlaces[0].Y);
		BestYawDeg = DemoPlaces[0].Yaw;
		return;
	}
	const std::vector<wbg::Town> Towns = C.towns();
	const wbg::Town* Big = nullptr;
	for (const wbg::Town& T : Towns) { if (!Big || T.houses > Big->houses) { Big = &T; } }
	if (!Big) { FWbChain::FrameCamp(Game, Best, Best, &BestYawDeg); return; }     // 2a: a camp in the first view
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
	FWbChain::FrameCamp(Game, Town, Best, &BestYawDeg);     // 2a: the camp nearest the town in the first view, with the town when both fit
	Best.X = FMath::Clamp(Best.X, 10.0, Mw - 10.0);
	Best.Y = FMath::Clamp(Best.Y, 10.0, Mh - 10.0);
	UE_LOG(LogWb, Display, TEXT("LogWb: first view: %s (%d houses) at %.1f,%.1f, yaw %.0f"), UTF8_TO_TCHAR(Big->name.c_str()), Big->houses, Best.X, Best.Y, BestYawDeg);
}

void AWbWarmup::PlaceTitle()
{
	if (Game->IsDemo()) { BeginTitle(); return; }     // title-demo: the director over the demo railway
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
	// fix-2a: the whole loading screen in a time box. The first start (2026-11-22, on screen with vsync at 60 Hz)
	// took 79.7 s: every one of the tour's 40 views ran to its 120-frame limit, as a capped frame never counted as quick.
	Budget = FMath::Clamp(double(FWbTune::Get().F(TEXT("warmup.budget_s"), 8.0f)), 2.0, 60.0);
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
	if (CapFps > 0.0f)
	{
		// -wbcap: no frame shorter than 1/N (a sleep on the game thread, as a limiter does)
		const double Step = 1.0 / CapFps;
		double Now0 = FPlatformTime::Seconds();
		if (CapLast > 0.0 && Now0 < CapLast + Step) { FPlatformProcess::SleepNoStats(float(CapLast + Step - Now0)); Now0 = FPlatformTime::Seconds(); }
		CapLast = Now0;
	}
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
		if (StageFrames >= 2) { Next(SeedToMake || bLoadDemo ? EStage::MakeMap : EStage::Spawn); }
		if (Stage == EStage::Spawn || Stage == EStage::MakeMap) { Progress = 0.05f; }
		break;
	case EStage::MakeMap:
		if (bLoadDemo)
		{
			// title-demo: the handbook's example; refused (no save): the map in play stays as it is
			bLoadDemo = false;
			if (!Game->LoadGame(TEXT("demo.wbsave"))) { ExamplePlace = -1; }
		}
		else { Game->NewMap(SeedToMake); }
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
				// fix-2a: and the reserved path's band (M_WbBand), first drawn when a train is selected
				UMaterialInterface* Band = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Wb/M_WbBand.M_WbBand"), nullptr, LOAD_NoWarn | LOAD_Quiet);
				UMaterialInterface* Mats[] = { A.LandMaterial(), A.WaterMaterial(), A.LitMaterial(), GhostMid.Get(), Band };
				for (int32 i = 0; i < 5; ++i)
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
		// fix-2a: the engine's queue is given at most until 45 % of the time box is spent (the tour needs the rest)
		const double SettleFor = FMath::Max(0.5, Budget * 0.45 - (StageAt - StartedAt));
		Progress = FMath::Max(Progress, 0.70f + 0.12f * FMath::Clamp(float((Now - StageAt) / SettleFor), 0.0f, 1.0f));
		if ((StageFrames >= 6 && Left == 0) || (StageFrames >= 3 && Now - StageAt > SettleFor))
		{
			UE_LOG(LogWb, Display, TEXT("LogWb: warm-up: %d meshes drawn, precache settled in %.1f s (%d left)"), ToSpawn.Num(), Now - StageAt, Left);
			if (ToSpawn.Num()) { bWarmedOnce = true; }
			Clear();
			// The tour: the places the player will see first, near and far.
			TourViews.Reset();
			const wbg::Core& C = Game->Core();
			const double Mw = C.width(), Mh = C.height();
			// fix-2a: the most important views first, as the time box may end the tour before its last view. First
			// where the player starts (the first view and the title's), then the title's places over the demo railway
			// as the director first shows them, then the towns, then close-to-whole-map looks, the quarters, and the
			// demo places from other sides.
			TourViews.Add(FVector4(Best.X, Best.Y, BestYawDeg, 40.0));
			TourViews.Add(FVector4(Best.X, Best.Y, BestYawDeg + 25.0, 28.0));
			TourViews.Add(FVector4(Best.X, Best.Y, BestYawDeg, 12.0));
			TourViews.Add(FVector4(Best.X, Best.Y, BestYawDeg, 80.0));
			if (Game->IsDemo()) { for (const FDemoPlace& P : DemoPlaces) { TourViews.Add(FVector4(P.X, P.Y, P.Yaw, P.Tiles * 1.06)); } }
			TourViews.Add(FVector4(Best.X, Best.Y, BestYawDeg + 90.0, 24.0));
			for (const wbg::Town& T : C.towns()) { if (TourViews.Num() < 20) { TourViews.Add(FVector4(T.cx + 0.5, T.cy + 0.5, -45.0, 20.0)); } }
			// close, then out to the whole map, as a player zooms out (the first whole-map look after a close one cost
			// 20-38 ms frames when only the whole map was toured)
			for (int32 q = 0; q < 4; ++q)
			{
				TourViews.Add(FVector4(Best.X, Best.Y, -45.0 + 90.0 * q, 24.0));
				TourViews.Add(FVector4(Mw * 0.5, Mh * 0.5, -45.0 + 90.0 * q, 128.0));
			}
			for (int32 q = 0; q < 4; ++q) { TourViews.Add(FVector4(Mw * (q % 2 ? 0.72 : 0.28), Mh * (q / 2 ? 0.72 : 0.28), -45.0 + 90.0 * q, 64.0)); }
			// title-demo: the title's places from the sides a follow or an orbit may turn to
			if (Game->IsDemo())
			{
				for (const FDemoPlace& P : DemoPlaces)
				{
					TourViews.Add(FVector4(P.X, P.Y, P.Yaw + 120.0, 22.0));
					TourViews.Add(FVector4(P.X, P.Y, P.Yaw - 120.0, 22.0));
				}
			}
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
		// fix-2a: "quick" is measured against the tour's typical frame (its 30th percentile), not its quickest: on a
		// screen with vsync one short frame made the quickest a few ms, no 16.7 ms frame counted as quick, and every
		// view ran to its limit. A view: at least 6 frames (16 for a wide one), then 3 quick ones in a row, at most 45.
		// The tour ends early when the time box is spent; the views are ordered by importance.
		if (StageFrames == 1) { TourAt = 0; ViewFrames = 0; QuickRun = 0; TourMinMs = 1000.0f; TourMs.Reset(); TourTimeouts = 0; }
		const double TourEnd = Budget - 0.35;     // the final frames and the fade
		const bool bOutOfTime = !bOldRule && Now - StartedAt > TourEnd;
		if (TourAt < TourViews.Num() && !bOutOfTime)
		{
			if (ViewFrames == 0)
			{
				const FVector4& V = TourViews[TourAt];
				if (AWbCameraRig* Rig = Game->GetRig()) { Rig->Place(FVector2D(V.X, V.Y), V.Z, V.W); }
				QuickRun = 0;
			}
			++ViewFrames;
			const float Ms = Dt * 1000.0f;
			TourMinMs = FMath::Min(TourMinMs, Ms);
			TourMs.Add(Ms);
			float Typical = Ms;
			if (TourMs.Num() >= 4)
			{
				const int32 From = FMath::Max(0, TourMs.Num() - 90);
				TArray<float> Recent(TourMs.GetData() + From, TourMs.Num() - From);
				Recent.Sort();
				Typical = Recent[Recent.Num() * 3 / 10];
			}
			const float Base = bOldRule ? TourMinMs : Typical;     // -wbwarmold: the rule the first start ran with
			QuickRun = ViewFrames > 2 && Ms < FMath::Max(13.0f, Base * 1.35f + 2.0f) ? QuickRun + 1 : 0;
			const int32 MinFrames = bOldRule ? (TourViews[TourAt].W >= 60.0 ? 30 : 8) : (TourViews[TourAt].W >= 60.0 ? 16 : 6);     // wide views longer: more comes into sight
			const int32 NeedQuick = bOldRule ? 4 : 3;
			const bool bLimit = ViewFrames >= (bOldRule ? 120 : 45);
			if ((ViewFrames >= MinFrames && QuickRun >= NeedQuick) || bLimit) { TourTimeouts += (bLimit && QuickRun < NeedQuick) ? 1 : 0; ++TourAt; ViewFrames = 0; }
		}
		// honest progress: the views done, or the time box spent, whichever is further
		const float ByViews = float(TourAt) / FMath::Max(1, TourViews.Num());
		const float ByTime = float(FMath::Clamp((Now - StageAt) / FMath::Max(0.3, TourEnd - (StageAt - StartedAt)), 0.0, 1.0));
		Progress = FMath::Max(Progress, 0.82f + 0.15f * FMath::Clamp(FMath::Max(ByViews, ByTime), 0.0f, 1.0f));
		if ((TourAt >= TourViews.Num() && (Pending() == 0 || (bOldRule && Now - StageAt > 30.0))) || bOutOfTime)
		{
			TArray<float> Sorted = TourMs;
			Sorted.Sort();
			UE_LOG(LogWb, Display, TEXT("LogWb: warm-up: %d of %d views toured in %.1f s (%d frames, typical %.1f ms, quickest %.1f ms, %d at their limit, %d PSOs pending)%s"),
				FMath::Min(TourAt, TourViews.Num()), TourViews.Num(), Now - StageAt, TourMs.Num(), Sorted.Num() ? Sorted[Sorted.Num() * 3 / 10] : 0.0f, TourMinMs, TourTimeouts, Pending(),
				bOutOfTime ? TEXT(", time box reached") : TEXT(""));
			Next(EStage::Final);
		}
		break;
	}
	case EStage::Final:
		Progress = 1.0f;
		// The camera where the player starts: the title view behind the menu, or the first view easing in.
		if (StageFrames == 1)
		{
			if (ExamplePlace >= 0) { ShowExample(ExamplePlace, false); }     // title-demo: the handbook's example
			else if (Game->GetScript()) { if (AWbCameraRig* Rig = Game->GetRig()) { Rig->Place(Best, BestYawDeg, FWbTune::Get().F(TEXT("cam.start_tiles"), 40.0f)); } }
			else if (Game->GetScreen() == EWbScreen::Menu && !Game->InGame() && !bPlayAfter) { PlaceTitle(); }
			else if (AWbCameraRig* Rig = Game->GetRig()) { Rig->Place(Best, BestYawDeg, FWbTune::Get().F(TEXT("cam.start_tiles"), 40.0f) * 2.0); }
		}
		if (StageFrames >= 4)
		{
			UE_LOG(LogWb, Display, TEXT("LogWb: loading screen: %.1f s (warm-up %s)"), Now - StartedAt, Enabled() ? TEXT("on") : TEXT("off"));
			Stage = EStage::Idle;
			if (Game->GetScript()) { Fade = 0.0f; }
			if (bPlayAfter) { bPlayAfter = false; Game->EnterGame(); }
			if (Game->InGame() && !Game->GetScript() && ExamplePlace < 0) { StartEase(); }
			ExamplePlace = -1;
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

// ------------------------------------------------------------------------------------------------ the title over the demo railway

void AWbWarmup::BeginTitle()
{
	bTitle = true;
	TitleStage = ETitle::Run;
	TitleFadeA = 0.0f;
	ShotsMade = 1;
	RecentPlaces.Reset();
	RecentTrains.Reset();
	TrainIds.Reset(); TrainPos.Reset(); TrainVel.Reset();
	SampleT = 0.0;
	// The first view: the busiest corner, a little longer than the others.
	const FDemoPlace& P = DemoPlaces[0];
	Shot = FTitleShot();
	Shot.Place = 0;
	Shot.Focus = FVector2D(P.X, P.Y);
	Shot.Yaw = P.Yaw - 8.0;
	Shot.YawRate = FWbTune::Get().F(TEXT("title.orbit_deg_s"), 1.1f);
	Shot.Tiles = P.Tiles;
	Shot.Len = FWbTune::Get().F(TEXT("title.shot_s"), 13.0f) + 4.0;
	RecentPlaces.Add(0);
	ShotT = StageT = 0.0;
	StageFramesT = 0;
	PoseLast = TitlePose(Shot, 0.0);
	SampleTrains(0.0f);
	UE_LOG(LogWb, Display, TEXT("LogWb: title: over the demo railway, %d trains"), TrainIds.Num());
}

void AWbWarmup::EndTitle()
{
	bTitle = false;
	TitleFadeA = 0.0f;
}

void AWbWarmup::ForceShot(int32 Place)
{
	if (!bTitle) { BeginTitle(); }
	SampleTrains(1.0f);
	FTitleShot S;
	if (Place >= 0 && Place < NumDemoPlaces)
	{
		const FDemoPlace& P = DemoPlaces[Place];
		S.Place = Place;
		S.Focus = FVector2D(P.X, P.Y);
		S.Yaw = P.Yaw - 8.0;
		S.YawRate = FWbTune::Get().F(TEXT("title.orbit_deg_s"), 1.1f);
		S.Tiles = P.Tiles;
		S.Len = FWbTune::Get().F(TEXT("title.shot_s"), 13.0f);
	}
	else
	{
		// the train nearest the lake bridge, seen from ahead and to the side
		int32 Near = INDEX_NONE;
		double BestD = 1e9;
		for (int32 i = 0; i < TrainIds.Num(); ++i)
		{
			const double D = FVector2D::Distance(TrainPos[i], FVector2D(DemoPlaces[BridgePlace].X, DemoPlaces[BridgePlace].Y));
			if (D < BestD) { BestD = D; Near = i; }
		}
		if (Near == INDEX_NONE) { return; }
		S.Place = -1;
		S.Train = TrainIds[Near];
		S.Focus = TrainPos[Near];
		const double Heading = FMath::RadiansToDegrees(FMath::Atan2(-TrainVel[Near].Y, TrainVel[Near].X));
		S.Yaw = Heading + 125.0;
		S.YawRate = -0.7;
		S.Tiles = FWbTune::Get().F(TEXT("title.follow_tiles"), 18.0f);
		S.Len = FWbTune::Get().F(TEXT("title.shot_s"), 13.0f) + 2.0;
		FollowFocus = TrainPos[Near] + TrainVel[Near] * 1.2;
	}
	Shot = S;
	ShotT = StageT = 0.0;
	StillT = 0.0;
	StageFramesT = 0;
	TitleStage = ETitle::Run;
	TitleFadeA = 0.0f;
}

int32 AWbWarmup::ExamplePlaceFor(const FString& Page)
{
	// the handbook's signal pages (Lang/nl_handbook.txt) and where the demo railway shows them working
	if (Page == TEXT("signals") || Page == TEXT("path")) { return 0; }     // the junction: a path signal on each leg
	if (Page == TEXT("which")) { return 1; }                               // the terminus: entries and platform exits
	if (Page == TEXT("oneway")) { return 4; }                              // the double line through Lindir
	if (Page == TEXT("stuck")) { return 3; }                               // the passing loop: trains waiting for each other
	return -1;
}

void AWbWarmup::ShowExample(int32 Place, bool bLoad)
{
	if (Place < 0 || Place >= NumDemoPlaces) { return; }
	if (bLoad)
	{
		bLoadDemo = true;
		ExamplePlace = Place;
		Begin(0, true);
		return;
	}
	EndTitle();
	EaseT = -1.0f;
	const FDemoPlace& P = DemoPlaces[Place];
	if (AWbCameraRig* Rig = Game->GetRig()) { Rig->Place(FVector2D(P.X, P.Y), P.Yaw, FMath::Min(P.Tiles, 22.0)); }
}

const TCHAR* AWbWarmup::TitleCaption() const
{
	if (!bTitle) { return TEXT(""); }
	return Shot.Place >= 0 && Shot.Place < NumDemoPlaces ? DemoPlaces[Shot.Place].Caption : TEXT("Following a train");
}

void AWbWarmup::SampleTrains(float Dt)
{
	// The head of every train out on the line, and its velocity (tiles a second, from the last samples), four times a
	// second: what a shot is chosen by and what a follow tracks.
	SampleT -= Dt;
	if (SampleT > 0.0 && TrainIds.Num()) { return; }
	const double NowS = FPlatformTime::Seconds();
	const double Step = NowS - SampledAt;
	if (Step < 0.05 && TrainIds.Num()) { return; }     // asked twice in a frame (a shot's choice): the last sample stands
	SampleT = 0.25;
	SampledAt = NowS;
	TArray<uint32> Ids; TArray<FVector2D> Pos, Vel;
	for (const wbg::Train& Tr : Game->Core().trains(0.0f))
	{
		if (Tr.depot || Tr.vehicles.empty() || Tr.vehicles[0].in_depot) { continue; }
		const FVector2D P(Tr.vehicles[0].x, Tr.vehicles[0].y);
		FVector2D V(0, 0);
		const int32 Was = TrainIds.IndexOfByKey(Tr.id);
		if (Was != INDEX_NONE && Step > 0.0)
		{
			const FVector2D Vn = (P - TrainPos[Was]) / Step;
			V = Vn.Size() > 20.0 || Step > 1.0 ? TrainVel[Was] : FMath::Lerp(TrainVel[Was], Vn, 0.5);     // a turn at a buffer jumps the head
		}
		Ids.Add(Tr.id); Pos.Add(P); Vel.Add(V);
	}
	TrainIds = MoveTemp(Ids); TrainPos = MoveTemp(Pos); TrainVel = MoveTemp(Vel);
}

FVector4 AWbWarmup::TitlePose(const FTitleShot& S, double T) const
{
	const double A = FMath::Clamp(T / FMath::Max(S.Len, 1.0), 0.0, 1.2);
	const double Yaw = S.Yaw + S.YawRate * T;
	if (S.Place < 0) { return FVector4(FollowFocus.X, FollowFocus.Y, Yaw, S.Tiles); }
	// an orbit: turning slowly, drifting a little, coming a touch closer
	const FVector2D F = S.Focus + S.Drift * A;
	return FVector4(F.X, F.Y, Yaw, S.Tiles * (1.06 - 0.08 * Smooth(A)));
}

AWbWarmup::FTitleShot AWbWarmup::NextShot()
{
	SampleTrains(1.0f);
	const FWbTune& Tu = FWbTune::Get();
	const double ShotS = Tu.F(TEXT("title.shot_s"), 13.0f);
	const bool bLastFollow = Shot.Place < 0;
	FVector2D Bridge(DemoPlaces[BridgePlace].X, DemoPlaces[BridgePlace].Y);
	// The longest bridge's middle, should the demo change.
	{
		int32 Longest = 0;
		for (const wbg::Bridge& B : Game->Core().bridges())
		{
			const int32 L = FMath::Abs(B.bx - B.ax) + FMath::Abs(B.by - B.ay);
			if (L > Longest) { Longest = L; Bridge = FVector2D((B.ax + B.bx) * 0.5 + 0.5, (B.ay + B.by) * 0.5 + 0.5); }
		}
	}
	auto Moving = [&](int32 i) { return TrainVel[i].Size() > 0.3; };
	double BestScore = -1e9;
	FTitleShot Out;
	// A place: the trains in its view, and those on their way into it.
	for (int32 p = 0; p < NumDemoPlaces; ++p)
	{
		const FDemoPlace& Pl = DemoPlaces[p];
		const FVector2D C = p == BridgePlace ? Bridge : FVector2D(Pl.X, Pl.Y);
		double Score = p == 0 ? 0.3 : 0.0;
		for (int32 i = 0; i < TrainIds.Num(); ++i)
		{
			const FVector2D D = C - TrainPos[i];
			const double Dist = D.Size();
			if (Dist < Pl.Tiles * 0.38) { Score += Moving(i) ? 1.0 : 0.35; }
			else if (Dist < Pl.Tiles * 0.95 && Moving(i) && FVector2D::DotProduct(TrainVel[i], D) > 0.0) { Score += 0.6; }
		}
		const int32 Seen = RecentPlaces.Find(p);
		if (Seen != INDEX_NONE) { Score -= Seen == RecentPlaces.Num() - 1 ? 6.0 : 2.5; }
		// what the camera has just shown (a follow that ended at this place) is not shown again at once
		if (FVector2D::Distance(C, FVector2D(PoseLast.X, PoseLast.Y)) < Pl.Tiles * 0.4) { Score -= 2.0; }
		if (Score > BestScore)
		{
			BestScore = Score;
			Out = FTitleShot();
			Out.Place = p;
			Out.Focus = C;
			const double Sign = (ShotsMade % 2) ? 1.0 : -1.0;
			Out.Yaw = Pl.Yaw - Sign * 10.0;
			Out.YawRate = Sign * Tu.F(TEXT("title.orbit_deg_s"), 1.1f);
			// drift a tile and a half along the view's side
			const double R = FMath::DegreesToRadians(Out.Yaw + 90.0);
			Out.Drift = FVector2D(FMath::Cos(R), -FMath::Sin(R)) * 1.5 * Sign;
			Out.Tiles = Pl.Tiles;
			Out.Len = ShotS;
		}
	}
	// A train to ride along with: any one under way; one about to cross the lake bridge above all.
	for (int32 i = 0; i < TrainIds.Num(); ++i)
	{
		if (!Moving(i)) { continue; }
		double Score = 1.0;
		const FVector2D ToBridge = Bridge - TrainPos[i];
		if (ToBridge.Size() < 18.0 && FVector2D::DotProduct(TrainVel[i], ToBridge) > 0.0) { Score += 2.2; }
		for (int32 j = 0; j < TrainIds.Num(); ++j) { if (j != i && FVector2D::Distance(TrainPos[i], TrainPos[j]) < 10.0) { Score += 0.25; } }
		if (bLastFollow) { Score -= 0.8; }
		const int32 Seen = RecentTrains.Find(TrainIds[i]);
		if (Seen != INDEX_NONE) { Score -= 2.5; }
		if (Score > BestScore)
		{
			BestScore = Score;
			Out = FTitleShot();
			Out.Place = -1;
			Out.Train = TrainIds[i];
			Out.Focus = TrainPos[i];
			// seen from ahead and to the side, the train coming toward the camera across the view
			// of the views from ahead and to the side, the one nearest the camera's turn now (a glide never whirls)
			const double Heading = FMath::RadiansToDegrees(FMath::Atan2(-TrainVel[i].Y, TrainVel[i].X));
			double Turn = 1e9;
			for (const double Side : { 125.0, -125.0, 70.0, -70.0 })
			{
				const double Dy = FMath::Abs(FMath::FindDeltaAngleDegrees(PoseLast.Z, Heading + Side));
				if (Dy < Turn) { Turn = Dy; Out.Yaw = Heading + Side; Out.YawRate = Side > 0.0 ? -0.7 : 0.7; }
			}
			Out.Tiles = Tu.F(TEXT("title.follow_tiles"), 18.0f);
			Out.Len = ShotS + 2.0;
		}
	}
	if (Out.Place >= 0) { RecentPlaces.Add(Out.Place); if (RecentPlaces.Num() > 3) { RecentPlaces.RemoveAt(0); } }
	else { RecentTrains.Add(Out.Train); if (RecentTrains.Num() > 3) { RecentTrains.RemoveAt(0); } }
	++ShotsMade;
	UE_LOG(LogWb, Display, TEXT("LogWb: title: next shot %s (train %u), score %.1f"), Out.Place >= 0 ? DemoPlaces[Out.Place].Caption : TEXT("follow"), Out.Train, BestScore);
	return Out;
}

void AWbWarmup::TickTitle(float Dt, bool bCanFade)
{
	if (!bTitle) { return; }
	AWbCameraRig* Rig = Game->GetRig();
	if (!Rig) { return; }
	SampleTrains(Dt);
	Dt = FMath::Clamp(Dt, 0.0f, 0.1f);
	ShotT += Dt; StageT += Dt; ++StageFramesT;
	auto ToStage = [&](ETitle S) { TitleStage = S; StageT = 0.0; StageFramesT = 0; };
	auto Start = [&](const FTitleShot& S)
	{
		Shot = S;
		ShotT = 0.0;
		StillT = 0.0;
		if (S.Place < 0)
		{
			const int32 i = TrainIds.IndexOfByKey(S.Train);
			FollowFocus = i != INDEX_NONE ? TrainPos[i] + TrainVel[i] * 1.2 : S.Focus;
		}
	};
	// a follow: the focus eases after the train's head and a little ahead of it
	if (Shot.Place < 0)
	{
		const int32 i = TrainIds.IndexOfByKey(Shot.Train);
		if (i != INDEX_NONE)
		{
			const double Rate = 1.0;
			const FVector2D Target = TrainPos[i] + TrainVel[i] * (1.0 / Rate) + TrainVel[i].GetSafeNormal() * 1.5;
			FollowFocus += (Target - FollowFocus) * (1.0 - FMath::Exp(-Rate * Dt));
			StillT = TrainVel[i].Size() < 0.2 ? StillT + Dt : 0.0;
		}
		else { StillT += Dt; }
	}
	const double FadeOutS = 0.7, HoldS = 0.45, FadeInS = 1.1;
	FVector4 Pose = TitlePose(Shot, ShotT);
	switch (TitleStage)
	{
	case ETitle::Run:
	{
		TitleFadeA = 0.0f;
		const bool bOver = ShotT >= Shot.Len || (Shot.Place < 0 && StillT > 4.0 && ShotT > 7.0);
		if (!bOver) { break; }
		const FTitleShot N = NextShot();
		const FVector4 To = TitlePose(N, 0.0);
		const double D = FVector2D::Distance(FVector2D(Pose.X, Pose.Y), N.Place < 0 ? N.Focus : FVector2D(To.X, To.Y));
		if (D < FWbTune::Get().F(TEXT("title.glide_tiles"), 26.0f))
		{
			PoseFrom = Pose;
			GlideLen = FMath::Clamp(2.8 + D * 0.12, 2.8, 5.5);
			Start(N);
			ToStage(ETitle::Glide);
			Pose = PoseFrom;
		}
		else if (bCanFade) { NextUp = N; ToStage(ETitle::FadeOut); }
		else { Shot.Len += 4.0; ShotsMade--; }     // Settings is up: no fade under it; this shot goes on
		break;
	}
	case ETitle::Glide:
	{
		const FVector4 To = TitlePose(Shot, ShotT);
		const double A = Smooth(StageT / GlideLen);
		const double Yaw = PoseFrom.Z + FMath::FindDeltaAngleDegrees(PoseFrom.Z, To.Z) * A;
		const double Arc = 1.0 + 0.12 * FMath::Sin(PI * A);     // a little wider halfway: the glide reads as a move, not a slide
		Pose = FVector4(FMath::Lerp(PoseFrom.X, To.X, A), FMath::Lerp(PoseFrom.Y, To.Y, A), Yaw, FMath::Lerp(PoseFrom.W, To.W, A) * Arc);
		if (StageT >= GlideLen) { ToStage(ETitle::Run); }
		break;
	}
	case ETitle::FadeOut:
		TitleFadeA = float(Smooth(StageT / FadeOutS));
		if (StageT >= FadeOutS) { TitleFadeA = 1.0f; Start(NextUp); Pose = TitlePose(Shot, 0.0); ToStage(ETitle::Hold); }
		break;
	case ETitle::Hold:
		// behind the paper until the new view's frames are drawn and quick (nothing new appears in sight)
		TitleFadeA = 1.0f;
		if (StageT >= HoldS && StageFramesT >= 12) { ToStage(ETitle::FadeIn); }
		break;
	case ETitle::FadeIn:
		TitleFadeA = float(1.0 - Smooth(StageT / FadeInS));
		if (StageT >= FadeInS) { TitleFadeA = 0.0f; ToStage(ETitle::Run); }
		break;
	}
	PoseLast = Pose;
	// The title's column covers the left of the screen: the subject sits right of the middle, in the open part.
	const double R = FMath::DegreesToRadians(Pose.Z + 90.0);
	const FVector2D Right(FMath::Cos(R), -FMath::Sin(R));
	const FVector2D F = FVector2D(Pose.X, Pose.Y) - Right * Pose.W * FWbTune::Get().F(TEXT("title.offset"), 0.08f);
	Rig->Place(F, Pose.Z, Pose.W);
}
