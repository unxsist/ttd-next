// ui-alive (the night of 2026-11-23, the notes of step 2b-first-age section 5.3): the live window. The picture at the top
// of a train's, a works', a camp's, a station's or a town's card is a small window on that thing in the world: a second
// camera rendering into a small target, lit as the game, never the interface (the interface is Slate; a scene capture
// does not see it). Cheap by being small, by rendering only while a card asks for it (FWbDraw::LiveView, every frame it
// is drawn) and only every other frame (ui.live_every), and by being one: the first window asked for in a frame is the
// live one. Asked no more, the camera and its target are let go after two seconds.
//
// A train is followed from its front quarter, the camera turning gently with the line, so the engine stays in the
// picture and the land goes by. A place is looked at from the game camera's side, swaying a little.
//
// Tune (game/Content/Data/tune.txt): ui.live 0 switches it off; ui.live_every (frames between pictures, 2; never a
// multiple of 3: the notes of step 2b, sharp round 2), ui.live_every_tight (5, while the frame is tight unless
// ui.live_yield 0);
// ui.live_scale (target pixels per device pixel, 1.25); ui.live_train_tiles, ui.live_pitch; for measuring, ui.live_gi
// (0: no bounce light in the window) and ui.live_far (tiles: nothing drawn beyond). With Motion off in
// Settings, or on the Low preset, there are no live windows (FWbDraw::LiveView draws its fallback picture).
#include "Ui/WbUiCore.h"
#include "WbCamera.h"
#include "WbChain.h"
#include "WbChainDraw.h"
#include "WbSignals.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTrains.h"
#include "WbTune.h"
#include "WbWorld.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Containers/Ticker.h"
#include "Misc/App.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "RHI.h"
#include "Components/MeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	struct FWbLive
	{
		TWeakObjectPtr<UWbGame> Game;
		TWeakObjectPtr<ASceneCapture2D> Actor;
		TStrongObjectPtr<UTextureRenderTarget2D> Target;
		EWbLive What = EWbLive::Train;
		uint32 Id = 0;
		bool bHave = false;             // a thing is being shown
		uint64 AskFrame = 0;            // the frame it was last asked for
		double AskTime = -100.0;
		int32 Pictures = 0;             // pictures taken of this thing
		double ReadyAt = 0.0;           // when its first good picture was there (the fade)
		// a train: where it was, where it heads (eased)
		FVector LastPos = FVector::ZeroVector;
		FVector2D Heading = FVector2D(1.0, 0.0);
		bool bHeading = false;
		FVector Focus = FVector::ZeroVector;
		bool bFocus = false;
		FTSTicker::FDelegateHandle Ticker;
		uint32 DepotId = 0;             // the train last asked about, when, and whether it stood in its depot
		uint64 DepotFrame = 0;
		bool bInDepot = false;
		double Cover = 0.0;             // 0 in the open .. 1 under a station's roof (the camera comes down and round)
		double FrameS = 0.012;          // the GPU's time a frame, smoothed: the window yields when it is tight
		// measuring: wb.LiveStats
		int32 Taken = 0;
	};
	/** Never destroyed (as the picture atlas): its target must not be let go after the object system has shut down. */
	FWbLive& Live() { static FWbLive* Instance = new FWbLive(); return *Instance; }

	void Release()
	{
		if (ASceneCapture2D* A = Live().Actor.Get()) { A->Destroy(); }
		Live().Actor.Reset();
		Live().Target.Reset();
		Live().bHave = false;
		Live().Pictures = 0;
	}

	bool Tick(float)
	{
		// asked no more: let the camera and its target go
		if ((Live().Actor.IsValid() || Live().Target.IsValid()) && FPlatformTime::Seconds() - Live().AskTime > 2.0) { Release(); }
		return true;
	}

	/** The window never shows the interface. The interface proper is Slate and no camera sees it; but the world has
	 *  its own marks drawn for the player's eye: the ghost of a works being placed, the reach of a station, the tint on
	 *  a selected thing, the band under a train's reserved path, an event's rings. They are see-through meshes of the
	 *  chain's and the signals' drawing; the window leaves every see-through mesh of those two out. (Their solid
	 *  meshes are the world: camps, works, piles, signals. Water, steam and smoke belong to others and stay.) */
	void HideMarks(UWbGame* Game, USceneCaptureComponent2D* C)
	{
		C->HiddenComponents.Reset();
		const AActor* Owners[] = { Game->GetChainDraw(), Game->GetSignals() };
		for (const AActor* A : Owners)
		{
			if (!A) { continue; }
			TInlineComponentArray<UMeshComponent*> Meshes(A);
			for (UMeshComponent* Mesh : Meshes)
			{
				bool bSeeThrough = false;
				for (int32 i = 0; i < Mesh->GetNumMaterials() && !bSeeThrough; ++i)
				{
					const UMaterialInterface* Mat = Mesh->GetMaterial(i);
					const EBlendMode Mode = Mat ? Mat->GetBlendMode() : BLEND_Opaque;
					bSeeThrough = Mode != BLEND_Opaque && Mode != BLEND_Masked;
				}
				if (bSeeThrough) { C->HideComponent(Mesh); }
			}
		}
	}

	/** What the window looks at: the point, how wide the picture is there (Unreal units), and whether it is a train. */
	bool Subject(UWbGame* Game, EWbLive What, uint32 Id, FVector& OutAt, double& OutWide, bool& bTrain)
	{
		bTrain = false;
		AWbLand* Land = Game->GetLand();
		auto Ground = [&](double Tx, double Ty) { return Wb::ToUE(Tx, Ty, Land ? Land->SurfaceLevel(Tx, Ty) : 0.0); };
		auto Box = [&](const FIntRect& T, double Least)
		{
			const double Cx = (T.Min.X + T.Max.X) * 0.5, Cy = (T.Min.Y + T.Max.Y) * 0.5;
			OutAt = Ground(Cx, Cy) + FVector(0.0, 0.0, 420.0);     // a little up: chimneys and roofs stay in the picture
			const double Dx = T.Max.X - T.Min.X, Dy = T.Max.Y - T.Min.Y;
			OutWide = FMath::Max(Least, FMath::Sqrt(Dx * Dx + Dy * Dy) * 1.35) * Wb::TileUU;
		};
		switch (What)
		{
		case EWbLive::Train:
			bTrain = true;
			OutWide = double(FWbTune::Get().F(TEXT("ui.live_train_tiles"), 2.6f)) * Wb::TileUU;
			if (!Game->GetTrains() || !Game->GetTrains()->EnginePos(Id, OutAt)) { return false; }
			// in its depot there is no train to see (the playtest's finding 2: a strip of land beside the shed): no
			// window, the card keeps the train's still strip; the window opens when it is out. Asked of the core a few
			// times a second.
			if (Live().DepotId != Id || GFrameCounter - Live().DepotFrame > 12)
			{
				Live().DepotId = Id; Live().DepotFrame = GFrameCounter; Live().bInDepot = false;
				for (const wbg::TrainInfo& Ti : Game->Core().train_infos()) { if (Ti.id == Id) { Live().bInDepot = Ti.depot != 0; } }
			}
			return !Live().bInDepot;
		case EWbLive::Camp:
		case EWbLive::Works:
		case EWbLive::Station:
		{
			const FWbSite* S = Game->Chain().Site(What == EWbLive::Camp ? EWbSiteKind::Camp : What == EWbLive::Works ? EWbSiteKind::Works : EWbSiteKind::Station, Id);
			if (!S) { return false; }
			Box(S->Tiles, What == EWbLive::Station ? 3.0 : 3.4);
			return true;
		}
		case EWbLive::Depot:
			for (const auto& Dp : Game->Core().depots())
			{
				if (Dp.id != Id) { continue; }
				OutAt = Wb::ToUE(Dp.x + 0.5, Dp.y + 0.5, Dp.z) + FVector(0.0, 0.0, 200.0);
				OutWide = 2.6 * Wb::TileUU;
				return true;
			}
			return false;
		case EWbLive::Town:
			// the chain's town (the id its card has: the core's); the map's labels for a game without the chain's towns
			if (const FWbTown* Tn = Game->Chain().Town(Id))
			{
				// its middle: where the houses stand thickest, the window a small town's worth across
				const FIntRect C(Tn->Centre.X - 2, Tn->Centre.Y - 2, Tn->Centre.X + 3, Tn->Centre.Y + 3);
				Box(Tn->Tiles.Area() > 0 ? FIntRect(FMath::Max(Tn->Tiles.Min.X, C.Min.X - 2), FMath::Max(Tn->Tiles.Min.Y, C.Min.Y - 2), FMath::Min(Tn->Tiles.Max.X, C.Max.X + 2), FMath::Min(Tn->Tiles.Max.Y, C.Max.Y + 2)) : C, 5.0);
				OutWide = FMath::Min(OutWide, 9.0 * Wb::TileUU);
				return true;
			}
			if (AWbWorld* World = Game->GetScenery())
			{
				for (const FWbTownLabel& T : World->TownLabels())
				{
					if (T.Id != Id) { continue; }
					Box(FIntRect(T.Lo.X, T.Lo.Y, T.Hi.X + 1, T.Hi.Y + 1), 5.0);
					OutWide = FMath::Min(OutWide, 11.0 * Wb::TileUU);
					return true;
				}
			}
			return false;
		}
		return false;
	}

	UTexture* Ask(EWbLive What, uint32 Id, int32 DeviceW, int32 DeviceH, float& OutAlpha)
	{
		OutAlpha = 0.0f;
		UWbGame* Game = Live().Game.Get();
		const FWbTune& Tune = FWbTune::Get();
		if (!Game || !Game->GetWorld() || DeviceW < 32 || DeviceH < 32 || !Game->Settings().bUiMotion || Game->Settings().Preset <= 0 || Tune.F(TEXT("ui.live"), 1.0f) < 0.5f) { return nullptr; }
		// one window is live: the first asked for in a frame
		if (Live().bHave && Live().AskFrame == GFrameCounter && (Live().What != What || Live().Id != Id)) { return nullptr; }
		FVector At; double Wide = 0.0; bool bTrain = false;
		if (!Subject(Game, What, Id, At, Wide, bTrain)) { return nullptr; }
		const double Now = FPlatformTime::Seconds();
		const float Dt = FMath::Clamp(float(FApp::GetDeltaTime()), 0.0f, 0.1f);
		// (by frames, not the clock: a long frame, or a film that takes a second a frame, must not start the window afresh)
		const bool bNew = !Live().bHave || Live().What != What || Live().Id != Id || GFrameCounter - Live().AskFrame > 3;
		const bool bFirstThisFrame = Live().AskFrame != GFrameCounter || bNew;
		Live().What = What; Live().Id = Id; Live().bHave = true; Live().AskFrame = GFrameCounter; Live().AskTime = Now;
		if (bNew) { Live().Pictures = 0; Live().bHeading = false; Live().bFocus = false; }

		// the target, at the window's size (a little finer: it is shown a little smaller than it is made)
		const float Fine = FMath::Clamp(Tune.F(TEXT("ui.live_scale"), 1.25f), 0.5f, 2.0f);
		const int32 Tw = FMath::Clamp(FMath::RoundToInt(DeviceW * Fine / 8.0f) * 8, 64, 1024), Th = FMath::Clamp(FMath::RoundToInt(DeviceH * Fine / 8.0f) * 8, 64, 1024);
		UTextureRenderTarget2D* Rt = Live().Target.Get();
		// (the size is the first asker's in a frame: a second card showing the same thing at another size shares the
		// picture; it must not make the target anew every frame)
		if (!Rt || (bFirstThisFrame && (Rt->SizeX != Tw || Rt->SizeY != Th)))
		{
			Rt = NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient);
			Rt->RenderTargetFormat = Tune.F(TEXT("ui.live_srgb"), 0.0f) > 0.5f ? RTF_RGBA8_SRGB : RTF_RGBA8;
			Rt->ClearColor = FLinearColor(0.93f, 0.9f, 0.82f, 1.0f);
			Rt->bAutoGenerateMips = false;
			// a display gamma of 2.2 on a plain 8-bit target: looked at three ways in the game beside the world
			// (docs/steps/frames/n3_alive_live_colour.jpg), this is the one whose picture is lit as the game's;
			// without it, and with the sRGB target, the window came out dark and hard
			Rt->TargetGamma = Tune.F(TEXT("ui.live_gamma"), 2.2f);
			Rt->InitAutoFormat(Tw, Th);
			Rt->UpdateResourceImmediate(true);
			Live().Target.Reset(Rt);
			Live().Pictures = 0;
		}
		ASceneCapture2D* Actor = Live().Actor.Get();
		if (!Actor || Actor->GetWorld() != Game->GetWorld())
		{
			FActorSpawnParameters Sp;
			Sp.ObjectFlags = RF_Transient;
			Actor = Game->GetWorld()->SpawnActor<ASceneCapture2D>(FVector::ZeroVector, FRotator::ZeroRotator, Sp);
			if (!Actor) { return nullptr; }
			Live().Actor = Actor;
			Live().Pictures = 0;
			USceneCaptureComponent2D* C = Actor->GetCaptureComponent2D();
			C->bCaptureEveryFrame = false;
			C->bCaptureOnMovement = false;
			C->bAlwaysPersistRenderingState = true;     // the anti-aliasing and the bounce light keep their history between pictures
			C->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;     // lit and graded as the game
			C->bUseRayTracingIfEnabled = false;
			C->ShowFlags.SetMotionBlur(false);
			C->ShowFlags.SetVolumetricFog(false);
			C->ShowFlags.SetLensFlares(false);
			C->ShowFlags.SetBloom(false);
			C->ShowFlags.SetDepthOfField(false);
			if (!Live().Ticker.IsValid()) { Live().Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick), 0.5f); }
		}
		USceneCaptureComponent2D* C = Actor->GetCaptureComponent2D();
		C->TextureTarget = Rt;
		// measuring knobs: ui.live_gi 0 takes the bounce light out of the window, ui.live_far (tiles) cuts its distance
		const bool bGi = Tune.F(TEXT("ui.live_gi"), 1.0f) > 0.5f;
		C->ShowFlags.SetLumenGlobalIllumination(bGi);
		C->ShowFlags.SetLumenReflections(bGi);
		// n5-sharp (measuring the window's slow frames): its shadows, its clouds, its kept history
		C->ShowFlags.SetDynamicShadows(Tune.F(TEXT("ui.live_shadows"), 1.0f) > 0.5f);
		C->ShowFlags.SetCloud(Tune.F(TEXT("ui.live_clouds"), 1.0f) > 0.5f);
		C->bAlwaysPersistRenderingState = Tune.F(TEXT("ui.live_persist"), 1.0f) > 0.5f;
		const float Far = Tune.F(TEXT("ui.live_far"), 0.0f);
		C->MaxViewDistanceOverride = Far > 0.0f ? Far * float(Wb::TileUU) : -1.0f;

		if (bFirstThisFrame)
		{
			if (bNew || GFrameCounter % 20 == 0) { HideMarks(Game, C); }     // the world's own marks for the player stay out of the window
			// where the camera stands
			const double Fov = 18.0;
			C->FOVAngle = float(Fov);
			const double Aspect = double(Tw) / double(Th);
			// the picture is Wide across at the subject; a low window (wider than 16:10) keeps its height's worth
			const double Across = FMath::Max(Wide, Wide * Aspect / 1.6 * 0.8);
			double Dist = Across / (2.0 * FMath::Tan(FMath::DegreesToRadians(Fov * 0.5)));
			double Pitch = double(Tune.F(TEXT("ui.live_pitch"), bTrain ? -24.0f : -34.0f));
			double Yaw = Game->GetRig() ? Game->GetRig()->GetView().Yaw : 45.0;
			FVector Look = At;
			if (bTrain)
			{
				// from its front quarter: the heading eased from where the engine went, the camera ahead and to the side
				const FVector Move = At - Live().LastPos;
				if (!Live().bHeading)
				{
					// the first picture: the way the engine faces (the core's pose; asked once), so the camera stands
					// where it will stay when the train moves; without it, a calm side view along the game camera
					const double Y0 = FMath::DegreesToRadians(Yaw + 90.0);
					Live().Heading = FVector2D(FMath::Cos(Y0), FMath::Sin(Y0));
					for (const wbg::Train& T : Game->Core().trains(1.0f))
					{
						if (T.id != Id || T.vehicles.empty()) { continue; }
						const double Yv = FMath::DegreesToRadians(double(T.vehicles[0].yaw_deg));
						Live().Heading = FVector2D(FMath::Cos(Yv), -FMath::Sin(Yv));     // map (x east, y north) to Unreal (x, -y)
					}
					Live().bHeading = true;
				}
				else if (Move.SizeSquared2D() > 4.0 && Move.SizeSquared2D() < 4.0e6)
				{
					// turned by its angle (a train that reverses swings the camera round calmly; mixing the two
					// directions would pass through nothing and jump)
					const double A0 = FMath::Atan2(Live().Heading.Y, Live().Heading.X), A1 = FMath::Atan2(Move.Y, Move.X);
					const double Turned = A0 + FMath::FindDeltaAngleRadians(A0, A1) * (1.0 - FMath::Pow(2.0, -double(Dt) / 0.45));
					Live().Heading = FVector2D(FMath::Cos(Turned), FMath::Sin(Turned));
				}
				Live().LastPos = At;
				// under a station's roof (its tile is a platform's) the usual look from above shows the canopy, not
				// the train: the camera comes down and round to look along the platform, under the roof, and closer
				const FVector Mp = Wb::ToMap(At);
				const AWbLand* Ld = Game->GetLand();
				const int32 Tx = FMath::FloorToInt32(Mp.X), Ty = FMath::FloorToInt32(Mp.Y);
				// off by default (`ui.live_roof 1` turns it on): filmed on 2026-11-23 it showed the engine at an open
				// station's platform end, and at a station in a wood the low camera stood in a tree for the whole stop
				const bool bRoof = Tune.F(TEXT("ui.live_roof"), 0.0f) > 0.5f && Ld && Tx >= 0 && Ty >= 0 && Tx < Ld->MapW() && Ty < Ld->MapH() && Game->Core().tile(Tx, Ty).station != 0;
				if (bNew) { Live().Cover = bRoof ? 1.0 : 0.0; }
				Live().Cover += ((bRoof ? 1.0 : 0.0) - Live().Cover) * (1.0 - FMath::Pow(2.0, -double(Dt) / 0.35));
				Pitch = FMath::Lerp(Pitch, double(Tune.F(TEXT("ui.live_roof_pitch"), -9.0f)), Live().Cover);
				Dist *= FMath::Lerp(1.0, 0.78, Live().Cover);
				const double Hy = FMath::RadiansToDegrees(FMath::Atan2(Live().Heading.Y, Live().Heading.X));
				Yaw = Hy + 180.0 - FMath::Lerp(38.0, 13.0, Live().Cover);     // looking back at the engine from ahead, a little from the side
				Look = At - FVector(Live().Heading.X, Live().Heading.Y, 0.0) * (Wide * 0.2) + FVector(0.0, 0.0, 160.0);     // the engine in the front third
			}
			else
			{
				Yaw += 5.0 * FMath::Sin(Now * 2.0 * PI / 24.0);     // a place: a slow sway, so the window is never a still
			}
			// the look point eases (a train's steps, a card that changes its subject keep the window calm)
			if (!Live().bFocus) { Live().Focus = Look; Live().bFocus = true; }
			else { Live().Focus += (Look - Live().Focus) * (1.0 - FMath::Pow(2.0, -double(Dt) / 0.08)); }
			const FRotator Rot(Pitch, Yaw, 0.0);
			Actor->SetActorLocationAndRotation(Live().Focus - Rot.Vector() * Dist, Rot);

			// a picture now and then: the first three at once (the history settles), then every third frame (measured
			// on Top at 3440 x 1440 with 21 trains: a picture costs about 1.1 ms of GPU and 1.5 ms of frame whatever
			// its size and with or without bounce light, so the rate is what it costs: 0.4 ms a frame at every third).
			// When the card's own work is already tight (the GPU busy more than 15 ms of a frame) the window halves
			// its rate rather than take the frame under 60. The GPU's time, not the frame's length: under a frame cap
			// (the player plays capped just under the screen's 60) a frame is long while the card has room. (A card that does
			// not report its time reads 0: the window then never yields.)
			// n5-sharp (round 2): every second frame; every fifth when the frame is tight. A picture every third frame (the
			// old default, and every sixth too) made the game's slow frames with a train's card open (the F8
			// 2026-11-23): the window's view waited 45 ms for its occlusion results from the GPU
			// (OcclusionCullPipe > GPUBound_WaitingForGPUForOcclusionQueries) while a GPU memory pool was made. Measured on
			// the save from a fresh load over the same 24 s of the route, twice each, at a 60 cap: every 3rd frame p99
			// 18.5 / 24.1 ms, every 6th 18.6 / 17.7, every 2nd 16.69 / 16.69 with no frame over 16.8 ms. A rate that is a
			// multiple of 3 lines up with something (the occlusion queries' frames, by every sign); not proved. The
			// tight rate (5, ui.live_every_tight) is not a multiple of 3 but was not measured that way.
			Live().FrameS += (FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)) * 0.001 - Live().FrameS) * 0.05;
			int32 Every = FMath::Clamp(int32(Tune.F(TEXT("ui.live_every"), 2.0f)), 1, 12);
			if (Live().FrameS > 0.015 && Tune.F(TEXT("ui.live_yield"), 1.0f) > 0.5f) { Every = FMath::Clamp(int32(Tune.F(TEXT("ui.live_every_tight"), 5.0f)), 1, 12); }
			if (Live().Pictures < 4 || GFrameCounter % uint64(Every) == 0)
			{
				C->CaptureSceneDeferred();
				++Live().Taken;
				if (++Live().Pictures == 4) { Live().ReadyAt = Now; }
			}
		}
		// not fit to show yet (alpha 0, nothing drawn): a picture asked for is made a frame later, so the fourth asked
		// means three made of this thing: never a black or a stale one, and the first one fades in
		if (Live().Pictures < 4) { return Rt; }
		OutAlpha = FMath::Clamp(float((Now - Live().ReadyAt) / 0.22), 0.0f, 1.0f);
		return Rt;
	}
}

/** FWbHud::Init: the live windows look into this game's world. */
void WbLiveViewBind(UWbGame* Game)
{
	Live().Game = Game;
	GWbLiveViewAsk = &Ask;
}

/** How many pictures the live window has taken since the game began (measuring; scripts: expect live_min N). */
int32 WbLiveViewTaken() { return Live().Taken; }
