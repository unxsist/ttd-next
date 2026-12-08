#include "WbGame.h"
#include "Ui/WbSaveUi.h"
#include "WbAssets.h"
#include "WbAudio.h"
#include "WbBuildFx.h"
#include "WbCamera.h"
#include "WbChain.h"     // 2a
#include "WbChainDraw.h"     // 2a
#include "WbCommon.h"
#include "WbFeedback.h"
#include "WbLand.h"
#include "WbWorld.h"     // world-game: rivers, rocks, roads, houses, town names
#include "WbWarmup.h"    // first-view: loading screen, warm-up, first view
#include "WbSignals.h"    // 1c
#include "WbRail.h"
#include "WbScript.h"
#include "WbSky.h"
#include "WbTools.h"
#include "WbTrains.h"
#include "WbTune.h"
#include "Ui/WbHud.h"
#include "Ui/WbUiLang.h"

#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"     // s3b-sharp
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Widgets/SLeafWidget.h"

#include <algorithm>

// ------------------------------------------------------------------------------------------------ the root widget

class SWbRoot : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SWbRoot) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&, UWbGame* InGame) { Game = InGame; SetVisibility(EVisibility::Visible); }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(64.0, 64.0); }
	virtual bool SupportsKeyboardFocus() const override { return Game.IsValid() && (Game->Feedback().IsOpen() || Game->bRenaming); }
	virtual FReply OnKeyChar(const FGeometry&, const FCharacterEvent& E) override
	{
		return Game.IsValid() && Game->OnChar(E.GetCharacter()) ? FReply::Handled() : FReply::Unhandled();
	}
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const override
	{
		int32 Layer = LayerId;
		if (UWbGame* S = Game.Get()) { S->Paint(Out, Layer, G); }
		return Layer;
	}
	virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override
	{
		const UWbGame* S = Game.Get();
		if (S && S->GetScreen() == EWbScreen::None && const_cast<UWbGame*>(S)->Tools().GetTool() != EWbTool::None) { return FCursorReply::Cursor(EMouseCursor::Crosshairs); }
		return FCursorReply::Unhandled();
	}

private:
	TWeakObjectPtr<UWbGame> Game;
};

// ------------------------------------------------------------------------------------------------ input

/** Sees every mouse and key event first and hands it to the game (the F8 note, the interface, then the world). */
class FWbInput : public IInputProcessor
{
public:
	explicit FWbInput(UWbGame* InGame) : Game(InGame) {}
	virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
	virtual const TCHAR* GetDebugName() const override { return TEXT("Wb"); }

	bool Pos(const FPointerEvent& E, FVector2f& Out) const
	{
		UWbGame* G = Game.Get();
		const TSharedPtr<SWidget> Root = G ? G->GetRoot() : nullptr;
		if (!Root.IsValid()) { return false; }
		const FGeometry& Geo = Root->GetTickSpaceGeometry();
		Out = FVector2f(Geo.AbsoluteToLocal(E.GetScreenSpacePosition())) * Geo.Scale;
		return true;
	}
	static int32 Btn(const FKey& K) { return K == EKeys::LeftMouseButton ? 0 : K == EKeys::RightMouseButton ? 1 : K == EKeys::MiddleMouseButton ? 2 : -1; }

	virtual bool HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent& E) override
	{
		FVector2f P;
		UWbGame* G = Game.Get();
		if (!G || !Pos(E, P)) { return false; }
		return G->OnMouse(0, -1, P, E.IsControlDown(), E.IsShiftDown());
	}
	virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& E) override
	{
		FVector2f P;
		UWbGame* G = Game.Get();
		const int32 B = Btn(E.GetEffectingButton());
		if (!G || B < 0 || !Pos(E, P)) { return false; }
		return G->OnMouse(1, B, P, E.IsControlDown(), E.IsShiftDown());
	}
	virtual bool HandleMouseButtonUpEvent(FSlateApplication&, const FPointerEvent& E) override
	{
		FVector2f P;
		UWbGame* G = Game.Get();
		const int32 B = Btn(E.GetEffectingButton());
		if (!G || B < 0 || !Pos(E, P)) { return false; }
		return G->OnMouse(2, B, P, E.IsControlDown(), E.IsShiftDown());
	}
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& App, const FPointerEvent& E) override { return HandleMouseButtonDownEvent(App, E); }
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication&, const FPointerEvent& E, const FPointerEvent*) override
	{
		FVector2f P;
		UWbGame* G = Game.Get();
		if (!G || !Pos(E, P)) { return false; }
		return G->OnWheel(E.GetWheelDelta(), P);
	}
	virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& E) override
	{
		UWbGame* G = Game.Get();
		return G && G->OnKey(E.GetKey(), true, E.IsControlDown(), E.IsShiftDown(), E.IsAltDown(), E.IsRepeat());
	}
	virtual bool HandleKeyUpEvent(FSlateApplication&, const FKeyEvent& E) override
	{
		UWbGame* G = Game.Get();
		return G && G->OnKey(E.GetKey(), false, E.IsControlDown(), E.IsShiftDown(), E.IsAltDown(), false);
	}

private:
	TWeakObjectPtr<UWbGame> Game;
};

// ------------------------------------------------------------------------------------------------ life

UWbGame::UWbGame() {}
UWbGame::~UWbGame() {}

UWbGame* UWbGame::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UWbGame>() : nullptr;
}

void UWbGame::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!GEngine || !GEngine->GameViewport) { return; }
	const double T0 = FPlatformTime::Seconds();
	const TCHAR* Cmd = FCommandLine::Get();
	// No engine messages over the game (shader and texture preparation notes, "DisableAllScreenMessages").
	GEngine->bEnableOnScreenDebugMessages = false;
	GEngine->Exec(&InWorld, TEXT("DisableAllScreenMessages"));
	Set.Load();
	WbSetLanguage(Set.EffectiveLanguage());

	AssetsPtr = new FWbAssets();
	AssetsPtr->Init();
	CoreSim = new wbg::Core();
	ToolsPtr = new FWbTools(this);
	FeedbackPtr = new FWbFeedback(this);
	ChainPtr = new FWbChain(this);     // 2a
	HudPtr = new FWbHud(this);
	FString Error;
	if (!HudPtr->Init(Error)) { UE_LOG(LogWb, Error, TEXT("LogWb: the interface could not start: %s"), *Error); }

	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Sky = InWorld.SpawnActor<AWbSky>(P);
	Sky->Apply();
	Land = InWorld.SpawnActor<AWbLand>(P);
	Land->Init(this);
	Rail = InWorld.SpawnActor<AWbRail>(P);
	Rail->Init(this);
	Scenery = InWorld.SpawnActor<AWbWorld>(P);     // world-game
	Scenery->Init(this);
	Trains = InWorld.SpawnActor<AWbTrains>(P);
	Trains->Init(this);
	Fx = InWorld.SpawnActor<AWbBuildFx>(P);
	Fx->Init(this);
	Rig = InWorld.SpawnActor<AWbCameraRig>(P);
	Signals = InWorld.SpawnActor<AWbSignals>(P);     // 1c
	Signals->Init(this);
	ChainDraw = InWorld.SpawnActor<AWbChainDraw>(P);     // 2a
	ChainDraw->Init(this);
	Warmup = InWorld.SpawnActor<AWbWarmup>(P);     // first-view
	Warmup->Init(this);
	if (APlayerController* PC = InWorld.GetFirstPlayerController())
	{
		PC->SetViewTarget(Rig);
		PC->bShowMouseCursor = true;
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}

	// The map: a saved state (-load=, F8's game.wbsave) or a seed (-seed=, else the start map).
	FString LoadFile;
	uint64 StartSeed = 1;
	const bool bSeedGiven = FParse::Value(Cmd, TEXT("seed="), StartSeed);
	bool bLoaded = false;
	if (FParse::Value(Cmd, TEXT("load="), LoadFile))
	{
		TArray<uint8> Bytes;
		if (FFileHelper::LoadFileToArray(Bytes, *LoadFile))
		{
			std::vector<uint8> V(Bytes.GetData(), Bytes.GetData() + Bytes.Num());
			bLoaded = CoreSim->load(V);
		}
		UE_LOG(LogWb, Display, TEXT("LogWb: load %s: %s"), *LoadFile, bLoaded ? TEXT("ok") : TEXT("FAILED, a new map instead"));
	}
	if (bLoaded)
	{
		Seed = 0;
		Land->RebuildAll();
		Rail->RebuildAll();
		Scenery->RebuildAll();     // world-game
		Fx->Reset();
		Signals->Reset();     // 1c
		Rig->SetMap(CoreSim->width(), CoreSim->height());
		Rig->Place(FVector2D(CoreSim->width() * 0.5, CoreSim->height() * 0.5), -45.0, 40.0);
		SeenRevision = CoreSim->revision();
	}
	// title-demo: with no -load= and no -seed=, the title runs over the demo railway (a script run only with -wbdemo,
	// so the fixed-seed scripts keep their start map); missing or refused: a new map as before.
	else if (!bSeedGiven && (!FCString::Strifind(Cmd, TEXT("wbscript=")) || FParse::Param(Cmd, TEXT("wbdemo"))) && LoadGame(TEXT("demo.wbsave")))
	{
		Rig->Place(FVector2D(CoreSim->width() * 0.5, CoreSim->height() * 0.5), -45.0, 40.0);
		UE_LOG(LogWb, Display, TEXT("LogWb: title over the demo railway: %d trains"), CoreSim->train_count());
	}
	else { NewMap(StartSeed); }

	Root = SNew(SWbRoot, this);
	GEngine->GameViewport->AddViewportWidgetContent(Root.ToSharedRef(), 100);
	Input = MakeShared<FWbInput>(this);
	FSlateApplication::Get().RegisterInputPreProcessor(Input);
	ShotHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &UWbGame::OnScreenshot);

	FString ScriptFile;
	if (FParse::Value(Cmd, TEXT("wbscript="), ScriptFile))
	{
		ScriptPtr = new FWbScript(this, ScriptFile);
		bInGame = true;
		Screen = EWbScreen::None;
	}
	else if (FParse::Param(Cmd, TEXT("wbplay")) || bLoaded) { bInGame = true; Screen = EWbScreen::None; }
	ApplySettings();
	// first-view: the loading screen while every mesh and material is drawn once (WbWarmup.h); -nowarmup: none
	if (AWbWarmup::Enabled()) { Warmup->Begin(); } else { Warmup->SkipToControl(); }
	bStarted = true;
	UE_LOG(LogWb, Display, TEXT("LogWb: game ready in %.0f ms (seed %llu, %d x %d)"), (FPlatformTime::Seconds() - T0) * 1000.0, (unsigned long long)Seed, CoreSim->width(), CoreSim->height());
}

void UWbGame::Deinitialize()
{
	if (Input.IsValid() && FSlateApplication::IsInitialized()) { FSlateApplication::Get().UnregisterInputPreProcessor(Input); }
	Input.Reset();
	if (Root.IsValid() && GEngine && GEngine->GameViewport) { GEngine->GameViewport->RemoveViewportWidgetContent(Root.ToSharedRef()); }
	Root.Reset();
	UGameViewportClient::OnScreenshotCaptured().Remove(ShotHandle);
	if (ChainPtr && bStarted) { ChainPtr->SaveOnQuit(); }     // game-age 2b: the autosave at quit
	delete ScriptPtr; ScriptPtr = nullptr;
	delete FeedbackPtr; FeedbackPtr = nullptr;
	delete ChainPtr; ChainPtr = nullptr;     // 2a
	delete HudPtr; HudPtr = nullptr;
	delete ToolsPtr; ToolsPtr = nullptr;
	delete CoreSim; CoreSim = nullptr;
	delete AssetsPtr; AssetsPtr = nullptr;
	bStarted = false;
	Super::Deinitialize();
}

// ------------------------------------------------------------------------------------------------ the map and commands

void UWbGame::NewMap(uint64 InSeed)
{
	Seed = InSeed;
	bDemo = false;     // title-demo
	if (Warmup) { Warmup->EndTitle(); }
	const double T0 = FPlatformTime::Seconds();
	AWbWorld::ApplyOptions(*CoreSim);     // world-game: towns and rivers on or off (tune.txt world.*, the script's `world`)
	CoreSim->new_game(Seed, 128, 128);
	CoreSim->set_allow_90(Set.bAllow90);
	CoreSim->set_adjust_land(Set.bAdjustLand);     // land adjusts
	const double T1 = FPlatformTime::Seconds();
	Fx->Reset();
	if (Signals) { Signals->Reset(); }     // 1c
	if (ChainPtr) { ChainPtr->Reset(); }     // 2a
	if (ChainDraw) { ChainDraw->Reset(); }
	Land->RebuildAll();
	Rail->RebuildAll();
	Scenery->RebuildAll();     // world-game
	UndoOrigins.Reset();
	RedoOrigins.Reset();
	Rig->SetMap(CoreSim->width(), CoreSim->height());
	// The first view (art helper): not the map's middle blindly (often deep forest) but the nearby spot whose view has
	// the most varied land: some wood, some open grass, some water. Deterministic per map.
	FVector2D Start(CoreSim->width() * 0.5, CoreSim->height() * 0.5);
	{
		const int32 Mw = CoreSim->width(), Mh = CoreSim->height();
		double Best = 1e9;
		for (int32 Cy = Mh / 4; Cy <= Mh * 3 / 4; Cy += 4)
		{
			for (int32 Cx = Mw / 4; Cx <= Mw * 3 / 4; Cx += 4)
			{
				int32 Wood = 0, Wet = 0, N = 0;
				for (int32 Y = Cy - 8; Y < Cy + 8; ++Y)
				{
					for (int32 X = Cx - 14; X < Cx + 14; ++X)
					{
						if (X < 0 || Y < 0 || X >= Mw || Y >= Mh) { continue; }
						const wbg::Tile T = Core().tile(X, Y);
						++N; Wood += T.trees >= 2 ? 1 : 0; Wet += T.water ? 1 : 0;
					}
				}
				if (N == 0) { continue; }
				const double Fw = double(Wood) / N, Fa = double(Wet) / N;
				const double Score = FMath::Abs(Fw - 0.3) * 2.0 + (Fa < 0.03 ? 0.35 : FMath::Abs(Fa - 0.15)) + FVector2D(Cx - Mw * 0.5, Cy - Mh * 0.5).Size() * 0.004;
				if (Score < Best) { Best = Score; Start = FVector2D(Cx, Cy); }
			}
		}
	}
	if (!ScriptPtr) { FWbChain::FrameCamp(this, Start, Start); }     // 2a: a camp in the first view (scripts keep their start)
	Rig->Place(Start, -45.0, FWbTune::Get().F(TEXT("cam.start_tiles"), 40.0f));
	SeenRevision = CoreSim->revision();
	ToolsPtr->Invalidate();
	TickDebt = 0.0;
	UE_LOG(LogWb, Display, TEXT("LogWb: new map, seed %llu: made in %.0f ms, drawn in %.0f ms"), (unsigned long long)Seed, (T1 - T0) * 1000.0, (FPlatformTime::Seconds() - T1) * 1000.0);
}

void UWbGame::ShowExample(int32 Place)
{
	// title-demo: the handbook's example, on the demo railway
	if (bDemo) { Warmup->ShowExample(Place, false); return; }
	if (!ExampleArmed(Place)) { ExampleArm = Place; ExampleArmAt = FPlatformTime::Seconds(); return; }
	ExampleArm = -1;
	ToolsPtr->Cancel();
	ClosePanel();
	Warmup->ShowExample(Place, true);
}

bool UWbGame::LoadGame(const FString& File)
{
	const FString Path = FPaths::IsRelative(File) && !File.Contains(TEXT("/")) && !File.Contains(TEXT("\\")) ? Wb::DataDir() / File : File;
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path)) { UE_LOG(LogWb, Warning, TEXT("LogWb: load %s: no such file"), *Path); return false; }
	std::vector<uint8> V(Bytes.GetData(), Bytes.GetData() + Bytes.Num());
	if (!CoreSim->load(V)) { UE_LOG(LogWb, Warning, TEXT("LogWb: load %s: refused"), *Path); return false; }
	Seed = 0;
	bDemo = FPaths::GetCleanFilename(Path) == TEXT("demo.wbsave");     // title-demo
	Fx->Reset();
	if (Signals) { Signals->Reset(); }
	if (ChainPtr) { ChainPtr->Reset(); }     // 2a
	if (ChainDraw) { ChainDraw->Reset(); }
	Land->RebuildAll();
	Rail->RebuildAll();
	Scenery->RebuildAll();
	UndoOrigins.Reset();
	RedoOrigins.Reset();
	Rig->SetMap(CoreSim->width(), CoreSim->height());
	SeenRevision = CoreSim->revision();
	ToolsPtr->Invalidate();
	TickDebt = 0.0;
	UE_LOG(LogWb, Display, TEXT("LogWb: loaded %s"), *Path);
	return true;
}

namespace
{
	/** Building commands are undo steps; vehicles, orders and settings are not (docs/steps/1b section 6). */
	bool IsUndoStep(const wbg::Cmd& C)
	{
		switch (C.kind)
		{
		case wbg::CmdKind::Raise: case wbg::CmdKind::Lower: case wbg::CmdKind::BuildTrack: case wbg::CmdKind::RemoveTrack:
		case wbg::CmdKind::BuildBridge: case wbg::CmdKind::RemoveBridge: case wbg::CmdKind::BuildTunnel: case wbg::CmdKind::RemoveTunnel:
		case wbg::CmdKind::PlaceTrain: case wbg::CmdKind::RemoveTrain:
		case wbg::CmdKind::BuildSignal: case wbg::CmdKind::BuildSignals: case wbg::CmdKind::RemoveSignal: case wbg::CmdKind::RemoveSignals: case wbg::CmdKind::PlaceSuggested:     // 1c
		case wbg::CmdKind::PlaceWorks: case wbg::CmdKind::RemoveWorks:     // 2a
			return true;
		default:
			return false;
		}
	}
}

wbg::Result UWbGame::Exec(const wbg::Cmd& Cmd)
{
	++ExecSerial;
	// The build animation's ripple starts at the command's first tile (a drag's start, the first point of a land drag).
	const FVector2D Origin = (Cmd.kind == wbg::CmdKind::Raise || Cmd.kind == wbg::CmdKind::Lower) && Cmd.points.size() > 0
		? FVector2D(Cmd.points[0].x - 0.5, Cmd.points[0].y - 0.5) : FVector2D(Cmd.x, Cmd.y);
	Fx->SetNext(Origin, 1.0f, false);
	// step 3 round 2 (the newcomer's finding 6): a station built where the guide wanted one: the place it was to serve
	uint32 WantSite = 0;
	EWbSiteKind WantKind = EWbSiteKind::Works;
	if (Cmd.kind == wbg::CmdKind::BuildStation && ChainPtr)
	{
		for (const FWbGuideRing& Rg : ChainPtr->Guide().Rings)
		{
			if (!WantSite && (Rg.Kind == FName(TEXT("source")) || Rg.Kind == FName(TEXT("works")))) { WantSite = Rg.Id; WantKind = Rg.Kind == FName(TEXT("source")) ? EWbSiteKind::Source : EWbSiteKind::Works; }
		}
	}
	const double TExec0 = FPlatformTime::Seconds();     // fix-2a: what a build costs on the game thread, step by step
	const wbg::Result R = CoreSim->exec(Cmd);
	const double TExec1 = FPlatformTime::Seconds();
	UWbAudio::OnExec(Cmd, R);
	if (!R.ok && ChainPtr)
	{
		// s3c-c: a refused build and the guide's own place side by side, for the scripts' logs (one line)
		{
			const FWbGuide& Gf = ChainPtr->GuideFull();
			UE_LOG(LogWb, Display, TEXT("LogWb: refused cmd kind %d at %d,%d dir %d target %d (guide ghost %d at %d,%d turn %d kind %d): %s"), int32(Cmd.kind), Cmd.x, Cmd.y, int32(Cmd.dir), int32(Cmd.target),
				Gf.bGhost ? 1 : 0, Gf.GhostX, Gf.GhostY, Gf.GhostTurn, Gf.GhostKind, UTF8_TO_TCHAR(R.text.c_str()));
		}
		// s3c: every refusal says why in the log too (the stock: which good, how much of how much)
		if (!R.missing.empty())
		{
			const wbg::GoodShort& Gs = R.missing[0];
			const FWbGood* Gg = ChainPtr->Good(int32(Gs.good));
			// 3d: a stock that owes (a delivery to an ask took it below nothing) builds nothing until the works fill it
			if (Gs.have < 0) { ChainPtr->LogRefusal(FString::Printf(TEXT("The stock owes %lld %s: building waits until the works fill it"), (long long)-Gs.have, Gg ? *Gg->Name.ToLower() : TEXT("goods"))); }
			else { ChainPtr->LogRefusal(FString::Printf(TEXT("Not enough %s: %lld / %lld"), Gg ? *Gg->Name.ToLower() : TEXT("goods"), (long long)Gs.have, (long long)Gs.need)); }
		}
		else if (!R.text.empty()) { ChainPtr->LogRefusal(UTF8_TO_TCHAR(R.text.c_str())); }
	}
	if (!R.ok && !R.missing.empty() && HudPtr)
	{
		// 3b (never a dead end, everywhere): a click refused for want of goods answers at the pointer with the missing
		// goods' pictures and numbers, and their wells on the tray pulse
		HudPtr->ShortPop.Reset();
		HudPtr->ShortGoods.Reset();
		for (const wbg::GoodShort& Gs : R.missing) { HudPtr->ShortPop.Add({ int32(Gs.good), Gs.have, Gs.need }); HudPtr->ShortGoods.Add(int32(Gs.good)); }
		HudPtr->ShortPopAt = Pointer;
		HudPtr->ShortPopTime = HudPtr->ShortAt = FPlatformTime::Seconds();
	}
	const double TExec2 = FPlatformTime::Seconds();
	if (R.ok && IsUndoStep(Cmd))
	{
		UndoOrigins.Add(Origin);
		if (UndoOrigins.Num() > 100) { UndoOrigins.RemoveAt(0); }
		RedoOrigins.Reset();
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: exec %d (%d,%d)-(%d,%d) piece %d points %d: %s, +%d -%d pieces, %lld"), int32(Cmd.kind), Cmd.x, Cmd.y, Cmd.x1, Cmd.y1, int32(Cmd.piece),
		int32(Cmd.points.size()), R.ok ? TEXT("ok") : UTF8_TO_TCHAR(R.text.c_str()), int32(R.pieces_added.size()), int32(R.pieces_removed.size()), (long long)R.price.total());
	RefreshView(false);
	const double TExec3 = FPlatformTime::Seconds();
	ToolsPtr->Invalidate();
	const double TExec4 = FPlatformTime::Seconds();
	if (R.ok && Cmd.kind == wbg::CmdKind::BuildStation && ChainDraw)
	{
		// its reach flashes on the land (red when the place the guide meant lies outside it; that place's badge rings red)
		const FIntRect Area(FMath::Min(Cmd.x, Cmd.x1), FMath::Min(Cmd.y, Cmd.y1), FMath::Max(Cmd.x, Cmd.x1) + 1, FMath::Max(Cmd.y, Cmd.y1) + 1);
		const int32 Rc = int32(wbg::Core::reach());
		const FIntRect Reach(Area.Min - FIntPoint(Rc, Rc), Area.Max + FIntPoint(Rc, Rc));
		bool bMiss = false;
		if (WantSite && ChainPtr)
		{
			for (const FWbSite& St : ChainPtr->Sites())
			{
				if (St.Id != WantSite || St.Kind != WantKind) { continue; }
				bMiss = !(St.Tiles.Min.X < Reach.Max.X && St.Tiles.Max.X > Reach.Min.X && St.Tiles.Min.Y < Reach.Max.Y && St.Tiles.Max.Y > Reach.Min.Y);
			}
		}
		ChainDraw->FlashReach(Area, bMiss);
		MissStation = bMiss ? FIntPoint(Cmd.x, Cmd.y) : FIntPoint(-1, -1);
		if (bMiss && HudPtr) { HudPtr->ReachMissAt = FPlatformTime::Seconds(); HudPtr->ReachMissWorks = WantSite; HudPtr->ReachMissKind = uint8(WantKind); }
		UE_LOG(LogWb, Display, TEXT("LogWb: station built: its reach flashes%s"), bMiss ? TEXT(" red (the place the guide meant is outside it)") : TEXT(""));
	}
	if (R.ok)
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: build cost %.1f ms: core %.1f, sound %.1f, redraw %.1f (%s), tools %.1f"), (TExec4 - TExec0) * 1000.0, (TExec1 - TExec0) * 1000.0,
			(TExec2 - TExec1) * 1000.0, (TExec3 - TExec2) * 1000.0, *LastRedraw, (TExec4 - TExec3) * 1000.0);
	}
	return R;
}

bool UWbGame::Undo()
{
	// Undo plays the build animation backwards and faster: from the far end of the ripple back to where it began.
	// game-age 2b (playtest 2a finding 21): right after a refusal nothing was built, so an undo takes nothing back (it
	// used to undo the build before it); the next one undoes as always
	if (FPlatformTime::Seconds() - ToolsPtr->RefusedAt < FWbTune::Get().F(TEXT("undo.after_refusal_s"), 4.0f))
	{
		ToolsPtr->RefusedAt = -1e9;
		UWbAudio::OnUndo(false);
		HudPtr->Toast(TEXT("Nothing was built"), 1.6f);
		return false;
	}
	const FVector2D Origin = UndoOrigins.Num() ? UndoOrigins.Last() : FVector2D(-1, -1);
	if (Origin.X >= 0.0) { Fx->SetNext(Origin, FWbTune::Get().F(TEXT("anim.undo_speed"), 1.8f), true); }
	const wbg::Result R = CoreSim->undo();
	UWbAudio::OnUndo(R.ok);
	if (R.ok && UndoOrigins.Num()) { RedoOrigins.Add(UndoOrigins.Pop()); }
	RefreshView(false);
	ToolsPtr->Invalidate();
	HudPtr->Toast(R.ok ? TEXT("Undone") : FString(UTF8_TO_TCHAR(R.text.c_str())), 1.6f);
	return R.ok;
}

bool UWbGame::Redo()
{
	const FVector2D Origin = RedoOrigins.Num() ? RedoOrigins.Last() : FVector2D(-1, -1);
	if (Origin.X >= 0.0) { Fx->SetNext(Origin, FWbTune::Get().F(TEXT("anim.undo_speed"), 1.8f), false); }
	const wbg::Result R = CoreSim->redo();
	UWbAudio::OnUndo(R.ok);
	if (R.ok && RedoOrigins.Num()) { UndoOrigins.Add(RedoOrigins.Pop()); }
	RefreshView(false);
	ToolsPtr->Invalidate();
	HudPtr->Toast(R.ok ? TEXT("Done again") : FString(UTF8_TO_TCHAR(R.text.c_str())), 1.6f);
	return R.ok;
}

void UWbGame::RefreshView(bool bAll)
{
	const uint64 Rev = CoreSim->revision();
	if (!bAll && Rev == SeenRevision) { return; }
	const double T0 = FPlatformTime::Seconds();
	const wbg::Changes C = CoreSim->changed_since(SeenRevision);
	if (bAll || C.all) { Fx->Reset(); Land->RebuildAll(); Rail->RebuildAll(); Scenery->RebuildAll(); }
	else
	{
		TArray<FIntPoint> Tiles;
		Tiles.Reserve(int32(C.tiles.size()));
		for (const wbg::TileRef& T : C.tiles) { Tiles.Add(FIntPoint(T.x, T.y)); }
		// The build animation first: it compares what was drawn with what is now, and hides what it animates.
		const double A0 = FPlatformTime::Seconds();
		Fx->OnChanged(Tiles);
		const double A1 = FPlatformTime::Seconds();
		Land->Rebuild(Tiles);
		const double A2 = FPlatformTime::Seconds();
		Rail->Rebuild(Tiles);
		const double A3 = FPlatformTime::Seconds();
		Rail->RebuildStructures();
		const double A4 = FPlatformTime::Seconds();
		Scenery->Rebuild(Tiles);     // world-game
		const double A5 = FPlatformTime::Seconds();
		LastRedraw = FString::Printf(TEXT("%d tiles: fx %.1f, land %.1f, rail %.1f, structures %.1f, scenery %.1f"), Tiles.Num(), (A1 - A0) * 1000.0, (A2 - A1) * 1000.0,
			(A3 - A2) * 1000.0, (A4 - A3) * 1000.0, (A5 - A4) * 1000.0);
	}
	SeenRevision = Rev;
	UE_LOG(LogWb, Verbose, TEXT("LogWb: redrawn %d tiles in %.2f ms"), int32(C.tiles.size()), (FPlatformTime::Seconds() - T0) * 1000.0);
}

void UWbGame::SetSpeed(int32 InSpeed)
{
	Speed = InSpeed <= 0 ? 0 : InSpeed >= 4 ? 4 : 1;
}

void UWbGame::SetScreen(EWbScreen S)
{
	if (S == EWbScreen::Settings && Screen != EWbScreen::Settings) { ScreenBack = Screen; }
	Screen = S;
	if (S != EWbScreen::None) { ToolsPtr->Cancel(); }
}

void UWbGame::SetGrid(bool bOn)
{
	bGrid = bOn;
	Land->SetGrid(bOn);
}

void UWbGame::ApplySettings()
{
	WbSetLanguage(Set.EffectiveLanguage());
	WbGraphics::ApplyPreset(Set.Preset);
	HudPtr->SetUserScale(Set.UiScalePct);
	if (CoreSim->allow_90() != Set.bAllow90) { CoreSim->set_allow_90(Set.bAllow90); }
	if (CoreSim->adjust_land() != Set.bAdjustLand) { CoreSim->set_adjust_land(Set.bAdjustLand); }     // land adjusts
}

void UWbGame::SaveSettings() const { Set.Save(); }

void UWbGame::CycleMotionCheck()
{
	// s3b-sharp (the notes of step 3b), a test while a train runs: 1 anti-aliasing off (the game's frames of a
	// moving train are then as sharp as a standing one's, measured: a smear that stays is made after the game, by the
	// screen or the driver), 2 the steam off (its trail lies over the wagons), 3 TSR keeps more detail in motion (history
	// clamped to 2 samples instead of 4: sharper wagons, but a butterfly near a passing train can smudge), then back to
	// the preset. Not saved: a new start is always the normal picture.
	MotionCheck = (MotionCheck + 1) % 4;
	FWbTune::Get().Set(TEXT("steam.hide"), MotionCheck == 2 ? TEXT("1") : TEXT("0"));
	ApplySettings();
	auto CV = [](const TCHAR* Name, int32 V) { if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(Name)) { C->Set(V, ECVF_SetByCode); } };
	if (MotionCheck == 1) { CV(TEXT("r.AntiAliasingMethod"), 0); }
	if (MotionCheck == 3) { CV(TEXT("r.TSR.Velocity.WeightClampingSampleCount"), 2); }
	static const TCHAR* Says[4] = { TEXT("Motion check off"), TEXT("Motion check 1 of 3: anti-aliasing off"), TEXT("Motion check 2 of 3: steam off"),
		TEXT("Motion check 3 of 3: sharper motion") };
	if (HudPtr) { HudPtr->Toast(Says[MotionCheck], 4.0f); }
	UE_LOG(LogWb, Display, TEXT("LogWb: motion check %d (%s)"), MotionCheck, Says[MotionCheck]);
}

// ------------------------------------------------------------------------------------------------ the frame

void UWbGame::StepClock(float Dt)
{
	if (Speed <= 0 || FeedbackPtr->IsOpen()) { return; }
	TickDebt += FMath::Clamp(Dt, 0.0f, 0.1f) * Speed;
	const double TickS = 1.0 / 30.0;
	int32 Steps = 0;
	while (TickDebt >= TickS && Steps < 16)
	{
		const double S0 = FPlatformTime::Seconds();
		CoreSim->step(); TickDebt -= TickS; ++Steps;
		const double Ms = (FPlatformTime::Seconds() - S0) * 1000.0;
		if (Ms > 8.0) { UE_LOG(LogWb, Display, TEXT("LogWb: a slow core tick: %.1f ms (tick %llu)"), Ms, (unsigned long long)CoreSim->tick()); }     // step 3: measuring (the turn's tick)
	}
	if (Steps >= 16) { TickDebt = 0.0; }
}

void UWbGame::TickKeys(float Dt)
{
	if (Screen != EWbScreen::None || FeedbackPtr->IsOpen()) { return; }
	auto Down = [&](const FKey& K) { return Held.Contains(K) || (ScriptPtr && ScriptPtr->IsHeld(K)); };
	FVector2D Dir(0, 0);
	if (Down(EKeys::W) || Down(EKeys::Up)) { Dir.Y += 1; }
	if (Down(EKeys::S) || Down(EKeys::Down)) { Dir.Y -= 1; }
	if (Down(EKeys::D) || Down(EKeys::Right)) { Dir.X += 1; }
	if (Down(EKeys::A) || Down(EKeys::Left)) { Dir.X -= 1; }
	if (!Dir.IsNearlyZero()) { Rig->PanKeys(Dir.GetSafeNormal(), Dt); bFollow = false; LastCamAt = FPlatformTime::Seconds(); }
}

void UWbGame::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bStarted) { return; }
	// fix-2a: the F8 note's own frames are not play (its screenshots read the whole 3440 x 1440 frame back): a note's
	// "worst frame" was the note before it (the notes of 2026-11-22 and each followed one that was cancelled)
	const bool bNoteFrame = (FeedbackPtr && FeedbackPtr->IsOpen()) || bNoteLastFrame;
	bNoteLastFrame = FeedbackPtr && FeedbackPtr->IsOpen();
	if (!bNoteFrame)
	{
		if (FrameMs.Num() < 600) { FrameMs.Add(DeltaTime * 1000.0f); } else { FrameMs[FrameAt] = DeltaTime * 1000.0f; }
		FrameAt = (FrameAt + 1) % 600;
	}
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
	{
		const FIntPoint Vp = GEngine->GameViewport->Viewport->GetSizeXY();
		if (Vp.X > 0 && Vp.Y > 0) { ViewSize = FVector2f(Vp.X, Vp.Y); }
	}
	FeedbackPtr->Tick();
	const bool bLoading = Warmup->TickWarm(DeltaTime);     // first-view: the script and the keys wait for the loading screen
	if (ScriptPtr && !bLoading) { ScriptPtr->Tick(DeltaTime); }
	if (!bLoading) { TickKeys(DeltaTime); }
	if (!bInGame && bDemo) { if (!bLoading) { Warmup->TickTitle(DeltaTime, Screen == EWbScreen::Menu); } }     // title-demo: the director
	else if (Screen == EWbScreen::Menu && !bInGame) { Rig->Target().Yaw += DeltaTime * 1.5; }
	Rig->TickRig(DeltaTime, ViewSize, [this](double X, double Y) { return Land->SurfaceLevel(X / Wb::TileUU, -Y / Wb::TileUU) * Wb::LevelUU; });
	if (!FeedbackPtr->IsOpen()) { ToolsPtr->Tick(); }
	StepClock(DeltaTime);
	ChainPtr->Tick(DeltaTime);     // 2a: the chain's views, before the interface paints
	ChainDraw->TickDraw(DeltaTime);
	RefreshView(false);
	if (Scenery) { Scenery->DrainRebuilds(); }     // fix-2a: a build's scenery, over the frames after it
	Fx->TickFx(DeltaTime);
	Trains->Draw(float(FMath::Clamp(TickDebt * 30.0, 0.0, 1.0)));
	Signals->TickSignals(DeltaTime);     // 1c
	// The dock's subject may be gone (a sold train, a removed station or depot): it closes.
	if (Panel == EWbPanel::Train && !CoreSim->train(PanelId).id) { ClosePanel(); }
	else if (Panel == EWbPanel::Depot && !CoreSim->depot_view(PanelId).id) { ClosePanel(); }
	else if (Panel == EWbPanel::Station && StationName(PanelId) == TEXT("?")) { ClosePanel(); }
	if (Panel == EWbPanel::Depot)
	{
		// the depot panel always has a train picked while there is one inside (the newest)
		const std::vector<uint32> In = CoreSim->trains_in_depot(PanelId);
		if (std::find(In.begin(), In.end(), DepotSel) == In.end()) { DepotSel = In.size() ? In.back() : 0; }
	}
	if (bFollow && Panel == EWbPanel::Train)
	{
		FVector P;
		// n5-sharp (cam.follow_lock 1): the view placed on the engine as it is drawn this frame (it chased last frame's
		// place before, by the frame's time, so the train swung against the screen with every uneven frame)
		if (Trains->EnginePos(PanelId, P))
		{
			if (FWbTune::Get().F(TEXT("cam.follow_lock"), 1.0f) > 0.5f) { Rig->Follow(P, DeltaTime); }
			else { Rig->Target().Focus.X = P.X; Rig->Target().Focus.Y = P.Y; }
		}
	}
	Trains->TraceFrame(DeltaTime, float(FMath::Clamp(TickDebt * 30.0, 0.0, 1.0)));     // n5-sharp: train.trace
}

void UWbGame::Paint(FSlateWindowElementList& Out, int32& Layer, const FGeometry& Geometry)
{
	if (!bStarted || !HudPtr) { return; }
	const FVector2f Size = FVector2f(Geometry.GetLocalSize()) * Geometry.Scale;
	if (Size.X < 320.0f || Size.Y < 200.0f) { return; }
	HudPtr->bClean = FeedbackPtr->WantsClean();
	HudPtr->Paint(Out, Layer, FVector2f(Geometry.GetAbsolutePosition()), Size, float(FApp::GetDeltaTime()));
}

void UWbGame::PaintOverlay(FWbDraw& D)
{
	FeedbackPtr->Paint(D, HudPtr->GetScale(), HudPtr->W, HudPtr->H);
}

void UWbGame::OnScreenshot(int32 Width, int32 Height, const TArray<FColor>& Pixels)
{
	if (FeedbackPtr && FeedbackPtr->OnShot(Width, Height, Pixels)) { return; }
	if (ChainPtr && ChainPtr->OnShot(Width, Height, Pixels)) { return; }     // game-age 2b: a save's picture
	if (ScriptPtr) { ScriptPtr->OnShot(Width, Height, Pixels); }
}

// ------------------------------------------------------------------------------------------------ input

bool UWbGame::OnMouse(int32 Kind, int32 Button, const FVector2f& Px, bool bCtrl, bool bShift)
{
	if (!bStarted) { return false; }
	if (Warmup->IsBusy()) { return true; }     // first-view
	if (Kind == 1) { Warmup->CancelEase(); }
	Pointer = Px;
	bPointerIn = true;
	bCtrlHeld = bCtrl;
	bShiftHeld = bShift;
	if (FeedbackPtr->Mouse(Kind, Button, Px)) { return true; }
	if (Kind == 0)
	{
		if (bRightDrag) { DragMoved = FMath::Max(DragMoved, FVector2f::Distance(Px, DragFrom)); Rig->Grab(Px); }
		if (bMiddleDrag) { Rig->Turn(Px); }
		return false;
	}
	if (Kind == 1 && ChainPtr) { ChainPtr->TurnCameraCancel(); }     // step 3 round 2: a click cancels the turn's camera glide
	// The interface first: a press on a pane is the interface's, and so is its release.
	if (HudPtr->Mouse(Kind, Button, Px)) { return true; }
	if (Screen != EWbScreen::None) { return true; }
	if (Kind == 1)
	{
		// step 3: a left click on the world while the turn of an age plays skips it to its end (and does what it does)
		if (Button == 0 && ChainPtr && ChainPtr->Turn().bOn) { ChainPtr->TurnSkip(); }
		if (Button == 0) { if (ToolsPtr->GetTool() == EWbTool::None) { ClickWorld(); } else { ToolsPtr->Press(bCtrl); } }
		else if (Button == 1) { bRightDrag = true; DragFrom = Px; DragMoved = 0.0f; Rig->BeginGrab(Px); bFollow = false; LastCamAt = FPlatformTime::Seconds(); }
		else if (Button == 2) { bMiddleDrag = true; Rig->BeginTurn(Px); }
		return true;
	}
	if (Kind == 2)
	{
		if (Button == 0) { ToolsPtr->Release(); }
		else if (Button == 1)
		{
			bRightDrag = false;
			Rig->EndGrab();
			// A right click without a drag drops a drag in progress.
			if (DragMoved < 5.0f && ToolsPtr->IsDragging()) { ToolsPtr->Cancel(); }
			else if (DragMoved < 5.0f && ToolsPtr->GetTool() == EWbTool::Pick) { ToolsPtr->SetTool(EWbTool::None); }
		}
		else if (Button == 2) { bMiddleDrag = false; Rig->EndTurn(); }
		return true;
	}
	return false;
}

bool UWbGame::OnWheel(float Delta, const FVector2f& Px)
{
	if (!bStarted || FeedbackPtr->IsOpen() || Warmup->IsBusy()) { return true; }     // first-view
	Warmup->CancelEase();
	Pointer = Px;
	if (Screen != EWbScreen::None) { return true; }
	if (HudPtr->WantsPointer(Px)) { HudPtr->Wheel(Delta); return true; }
	Rig->ZoomAt(Delta, Px);
	LastCamAt = FPlatformTime::Seconds();
	return true;
}

bool UWbGame::OnChar(TCHAR Char)
{
	if (bRenaming)
	{
		if (Char >= 32 && Char != 127 && RenameText.Len() < 32) { RenameText.AppendChar(Char); }
		return true;
	}
	return FeedbackPtr && FeedbackPtr->Char(Char);
}

bool UWbGame::OnKey(const FKey& Key, bool bDown, bool bCtrl, bool bShift, bool bAlt, bool bRepeat)
{
	if (!bStarted) { return false; }
	if (Warmup->IsBusy()) { return true; }     // first-view: no input under the loading screen; a key ends the ease
	if (bDown) { Warmup->CancelEase(); }
	bCtrlHeld = bCtrl;
	bShiftHeld = bShift;
	if (!bDown) { Held.Remove(Key); return false; }
	if (FeedbackPtr->Key(Key, bShift, bCtrl, bAlt, 0)) { return true; }
	if (bRenaming)
	{
		// The station's name is being typed: the letters arrive as characters (OnChar); keys do nothing else.
		if (Key == EKeys::Enter) { Action(TEXT("rename_ok")); }
		else if (Key == EKeys::Escape) { Action(TEXT("rename_cancel")); }
		else if (Key == EKeys::BackSpace) { RenameText.LeftChopInline(1); }
		return true;
	}
	Held.Add(Key);
	if (ChainPtr) { ChainPtr->TurnCameraCancel(); }     // step 3 round 2: a key cancels the turn's camera glide
	if (bRepeat) { return true; }
	if (FWbSaveUi::Key(this, Key, bCtrl, bShift)) { Held.Remove(Key); return true; }     // 2b ui-age: Ctrl+Shift+S (the slots); Esc and Enter while the screen of saves is up
	if (Key == EKeys::Escape)
	{
		if (Screen == EWbScreen::None && ChainPtr && ChainPtr->Turn().bOn && !ChainPtr->Turn().bSkipped) { ChainPtr->TurnSkip(); }     // step 3: the turn of an age first (its end state at once)
		else if (Screen == EWbScreen::None && FPlatformTime::Seconds() - PickEndedAt < 1.5) { PickEndedAt = -1e9; }     // step 3 round 2: the Esc meant for the picking that has just ended by itself
		else if (Screen == EWbScreen::None && HudPtr && HudPtr->IsStockPanelOpen()) { HudPtr->StockPanelOpen(false); }     // n4-stock: the stock panel first
		else if (Screen == EWbScreen::Settings) { SetScreen(ScreenBack); }
		else if (Screen == EWbScreen::Menu) { if (bInGame) { SetScreen(EWbScreen::None); } }
		else if (HudPtr && HudPtr->IsAgeCardOpen()) { Action(TEXT("age_card_close")); }     // ui-alive: the end of the age's card, first
		else if (ChainPtr && ChainPtr->IsResearchOpen()) { Action(TEXT("research_close")); }     // 2a ui-panels: the tree first (playtest: before a tool hidden under it, e.g. Add stop's pick)
		else if (ToolsPtr->IsDragging() || ToolsPtr->GetTool() != EWbTool::None) { ToolsPtr->Cancel(); }
		else if (Panel != EWbPanel::None) { ClosePanel(); }
		else { SetScreen(EWbScreen::Menu); }
		return true;
	}
	if (bCtrl && Key == EKeys::S && bInGame && Screen == EWbScreen::None) { Held.Remove(Key); Action(TEXT("save_quick")); return true; }     // game-age 2b: Ctrl+S saves (never pans)
	if (bCtrl && Key == EKeys::Z) { if (bShift) { Redo(); } else { Undo(); } return true; }
	if (bCtrl && Key == EKeys::Y) { Redo(); return true; }
	if (bCtrl && Key == EKeys::N) { Action(TEXT("newmap")); return true; }
	if (Key == EKeys::Enter && Screen == EWbScreen::Menu) { Action(!bInGame && ChainPtr && ChainPtr->CanContinue() ? TEXT("save_continue") : bDemo && !bInGame ? TEXT("menu_newmap") : TEXT("menu_continue")); return true; }     // ui-alive (2b): with a save, Enter continues it     // first-view: Enter plays (title-demo: over the demo, a new map)
	if (Key == EKeys::E && Screen == EWbScreen::Menu && bDemo && !bInGame) { Action(TEXT("menu_explore")); return true; }     // title-demo
	// s3b-sharp: F7, the motion check, a minute's test of where a moving train's smear comes from while one runs
	if (Key == EKeys::F7 && !bCtrl && !bAlt && bInGame) { CycleMotionCheck(); return true; }
	if (Key == EKeys::F10) { SetScreen(Screen == EWbScreen::Settings ? ScreenBack : EWbScreen::Settings); return true; }
	if (Screen != EWbScreen::None) { return true; }
	if (bCtrl || bAlt) { return false; }
	if (Key == EKeys::T) { Action(TEXT("tool_track")); }
	else if (Key == EKeys::B) { Action(TEXT("tool_bridge")); }
	else if (Key == EKeys::N) { Action(TEXT("tool_tunnel")); }
	// playtest (2026-11-22): with a train's panel open, Delete belongs to its orders; with none selected it used to fall
	// through to the Remove tool, and the next click on the map removed
	else if (Key == EKeys::Delete && Panel == EWbPanel::Train) { if (SelOrder >= 0) { Action(TEXT("order_del")); } }
	else if (Key == EKeys::X || Key == EKeys::Delete) { Action(TEXT("tool_remove")); }
	else if (Key == EKeys::P) { Action(TEXT("tool_station")); }
	else if (Key == EKeys::O) { Action(TEXT("tool_depot")); }
	else if (Key == EKeys::Z) { Action(TEXT("tool_turn")); }
	else if (Key == EKeys::L) { Action(TEXT("trains")); }
	else if (Key == EKeys::Insert && Panel == EWbPanel::Train) { Action(TEXT("order_add")); }
	else if (Key == EKeys::Enter && Panel == EWbPanel::Train) { Action(TEXT("train_go")); }
	else if (Key == EKeys::I) { Action(TEXT("tool_signal")); }     // 1c
	else if (Key == EKeys::U) { Action(TEXT("sig_suggest")); }     // 1c
	else if (Key == EKeys::R) { Action(TEXT("tool_raise")); }
	else if (Key == EKeys::F) { Action(TEXT("tool_lower")); }
	else if (Key == EKeys::V) { Action(TEXT("tool_train")); }
	else if (Key == EKeys::K) { Action(TEXT("tool_works")); }     // 2a: the Works tool (the bar's works button)
	else if (Key == EKeys::H) { Action(TEXT("research_open")); }     // 2a: the research screen
	else if ((Key == EKeys::PageUp || Key == EKeys::PageDown) && ChainPtr && ChainPtr->IsResearchOpen()) { Action(Key == EKeys::PageUp ? TEXT("research_page_prev") : TEXT("research_page_next")); }     // step 3: the tree's pages
	else if (Key == EKeys::C) { Action(TEXT("stock_more")); }     // n4-stock: the stock panel
	else if (Key == EKeys::G) { SetGrid(!bGrid); }
	else if (Key == EKeys::M) { Action(TEXT("audio_mute")); }
	else if (Key == EKeys::SpaceBar) { SetSpeed(Speed == 0 ? 1 : 0); }
	else if (Key == EKeys::Tab) { SetSpeed(Speed == 4 ? 1 : 4); }
	else if (Key == EKeys::One) { SetSpeed(1); }
	else if (Key == EKeys::Q) { Rig->TurnStep(-1); LastCamAt = FPlatformTime::Seconds(); }
	else if (Key == EKeys::E) { Rig->TurnStep(1); LastCamAt = FPlatformTime::Seconds(); }
	else if (Key == EKeys::W || Key == EKeys::A || Key == EKeys::S || Key == EKeys::D || Key == EKeys::Up || Key == EKeys::Down || Key == EKeys::Left || Key == EKeys::Right) { return true; }
	else { return false; }
	return true;
}

// ------------------------------------------------------------------------------------------------ 1b: the dock

void UWbGame::OpenPanel(EWbPanel P, uint32 Id)
{
	if (P != Panel || Id != PanelId) { SelOrder = -1; bBuyList = false; bRenaming = false; bFollow = false; DepotSel = 0; }
	if (ToolsPtr->GetTool() == EWbTool::Pick && P != EWbPanel::Train) { ToolsPtr->SetTool(EWbTool::None); }
	Panel = P;
	PanelId = Id;
	if (P == EWbPanel::Depot)
	{
		const std::vector<uint32> In = CoreSim->trains_in_depot(Id);
		if (In.size() > 0 && !DepotSel) { DepotSel = In.back(); }
	}
}

void UWbGame::ClosePanel()
{
	if (ToolsPtr->GetTool() == EWbTool::Pick) { ToolsPtr->SetTool(EWbTool::None); }
	Panel = EWbPanel::None;
	PanelId = 0;
	SelOrder = -1;
	bFollow = false;
	bRenaming = false;
}

wbg::Result UWbGame::PanelExec(const wbg::Cmd& Cmd)
{
	// The depot a purchase or sale happens in (a sold train is gone afterwards, so look first).
	uint32 Depot = Cmd.kind == wbg::CmdKind::BuyVehicle ? Cmd.id : Cmd.kind == wbg::CmdKind::SellVehicle ? CoreSim->train(Cmd.id).depot : 0;
	const wbg::Result R = Exec(Cmd);
	ToolsPtr->LastExec = R;
	ToolsPtr->bLastExecOk = R.ok;
	++ToolsPtr->ExecCount;
	if (R.ok && Cmd.kind == wbg::CmdKind::CloneTrain && R.train) { Depot = CoreSim->train(R.train).depot; }
	if (!R.ok && !R.missing.empty())
	{
		// step 3 round 2 (the second tester's moment 1): refused for want of goods: no sentence; the wells of the goods
		// that are short pulse red on the tray, and the tile shows how much of its price the stock holds
		HudPtr->ShortGoods.Reset();
		for (const wbg::GoodShort& Gs : R.missing) { HudPtr->ShortGoods.Add(int32(Gs.good)); }
		HudPtr->ShortAt = FPlatformTime::Seconds();
	}
	else if (!R.ok && R.missing.empty() && R.key == "depot_beyond_train" && ChainPtr)
	{
		// s3d-c: head to head with no depot behind: which train to send instead, on the toast and in the log
		const FString Why = ChainPtr->DepotRefusal(Cmd.id);
		HudPtr->Toast(Why, 4.0f);
		ChainPtr->LogRefusal(Why);
	}
	else if (!R.ok && R.missing.empty()) { HudPtr->Toast(FString(UTF8_TO_TCHAR(R.text.c_str())), 2.5f); }
	else if (!FWbTools::CostText(R).IsEmpty())
	{
		// 2a: the goods it cost rise from the depot as a build's do from the pointer (no money any more)
		const FString Text = FWbTools::CostText(R);
		const wbg::DepotView Dv = Depot ? CoreSim->depot_view(Depot) : wbg::DepotView();
		bool bBack = false;
		const TArray<TPair<FName, int64>> Gs = FWbTools::CostGoods(R, bBack);     // game-age (2b finding 8): pictures, not words
		if (Dv.id) { HudPtr->AddCostFloat(Gs, bBack ? TEXT("+") : TEXT("−"), Wb::ToUE(Dv.x + 0.5, Dv.y + 0.5, Dv.z) + FVector(0.0, 0.0, 750.0)); }
		else { HudPtr->Toast(Text, 1.4f); }
	}
	return R;
}

void UWbGame::AddOrderPicked(uint32 Station, uint32 Depot)
{
	if (Panel != EWbPanel::Train || !PanelId) { return; }
	wbg::Cmd C;
	C.kind = wbg::CmdKind::AddOrder;
	C.id = PanelId;
	C.index = SelOrder;   // insert before the selected line, else at the end
	C.flag = Depot != 0;
	C.target = Depot ? Depot : Station;
	const size_t Before = CoreSim->orders(PanelId).size();
	const wbg::Result R = PanelExec(C);
	if (R.ok && SelOrder >= 0) { ++SelOrder; }
	// step 3 round 2 (the newcomer's finding 7): a new train's second stop ends the picking by itself (a further click
	// on the map added a third stop); an Esc pressed just after does nothing more (the card stays open)
	if (R.ok && Before == 1 && ToolsPtr->GetTool() == EWbTool::Pick) { ToolsPtr->SetTool(EWbTool::None); PickEndedAt = FPlatformTime::Seconds(); }
}

FString UWbGame::StationName(uint32 Id) const
{
	for (const wbg::Station& St : CoreSim->stations()) { if (St.id == Id) { return UTF8_TO_TCHAR(St.name.c_str()); } }
	return TEXT("?");
}

FString UWbGame::TrainStatusText(const wbg::TrainInfo& T) const
{
	// 1c: a train that waits at a signal says what it waits for ("Waiting for Train 4 to clear the junction"), a wreck "Crashed"
	// playtest (2026-11-22): a started train held in its depot by the depot rule said "Heading for Pellum" in the train
	// list; the core's own words ("Waiting in the depot for the line to clear") are asked for in a depot too
	// s3c: a waiting train says why, with what cures it ("this line can hold one train. Unlock Signalling ...")
	if (T.id && !T.stopped && ChainPtr)
	{
		const FString Why = ChainPtr->TrainWaitReason(T.id);
		if (!Why.IsEmpty()) { return Why; }
	}
	if (T.id && !T.stopped)
	{
		const FString W = UTF8_TO_TCHAR(CoreSim->wait_text(T.id).c_str());
		if (!W.IsEmpty() && (T.depot == 0 || W.StartsWith(TEXT("Waiting in the depot")))) { return W; }
	}
	switch (T.status)
	{
	case wbg::TrainStatus::Heading: return FString::Printf(TEXT("Heading for %s"), *StationName(T.status_station));
	case wbg::TrainStatus::Standing: return FString::Printf(TEXT("Standing at %s"), *StationName(T.status_station));
	case wbg::TrainStatus::Stopped: return TEXT("Stopped");
	case wbg::TrainStatus::InDepot: return TEXT("In depot");
	case wbg::TrainStatus::NoWay: return FString::Printf(TEXT("No track leads to %s"), *StationName(T.status_station));
	case wbg::TrainStatus::HeadingDepot: return TEXT("Heading for the depot");
	case wbg::TrainStatus::NoWayDepot: return TEXT("No track leads to the depot");
	default: return TEXT("No orders");
	}
}

uint32 UWbGame::TrainAt(const FVector2f& Px) const
{
	if (!Rig) { return 0; }
	uint32 Best = 0;
	float BestD = 22.0f * HudPtr->GetScale();
	const double RailTop = AWbRail::RailTopUU();
	for (const wbg::Train& Tr : CoreSim->trains(0.0f))
	{
		for (const wbg::Vehicle& V : Tr.vehicles)
		{
			if (V.in_depot) { continue; }
			FVector2f P;
			if (!Rig->Project(Wb::ToUE(V.x, V.y, V.z) + FVector(0, 0, RailTop + 150.0), P)) { continue; }
			const float D = FVector2f::Distance(P, Px);
			if (D < BestD) { BestD = D; Best = Tr.id; }
		}
	}
	return Best;
}

bool UWbGame::ClickWorld()
{
	// playtest 2a: what lies under the click now (the sign and the hover tile were last frame's: a click right after a
	// move opened nothing, or the place the pointer had left)
	if (const uint32 St = HudPtr->SignUnder(Pointer)) { OpenPanel(EWbPanel::Station, St); return true; }
	if (const uint32 Tr = TrainAt(Pointer)) { OpenPanel(EWbPanel::Train, Tr); return true; }
	ToolsPtr->UpdateHover();
	const FWbTools& T = *ToolsPtr;
	if (!T.bHover) { return false; }
	const wbg::Tile Ti = CoreSim->tile(T.HoverTile.X, T.HoverTile.Y);
	{
		// 3b (M14: "it plays itself"): a ghost never builds. A click on it with no tool in hand picks the tool that builds
		// it (the works' kind with it); the player then builds it piece by piece, as the tool really builds
		const FWbGuide& Gd = ChainPtr->Guide();
		const FIntRect Near(Gd.GhostTiles.Min - FIntPoint(1, 1), Gd.GhostTiles.Max + FIntPoint(1, 1));
		if (Gd.bGhost && !Gd.bQuiet && Near.Contains(T.HoverTile) && !Ti.depot && !Ti.station) { Action(TEXT("tool_works")); return true; }
		const FIntRect NearCmd(Gd.CmdTiles.Min - FIntPoint(1, 1), Gd.CmdTiles.Max + FIntPoint(1, 1));
		if (Gd.CmdKind != 0 && !Gd.bQuiet && NearCmd.Contains(T.HoverTile) && !Ti.depot && !Ti.station)
		{
			const wbg::CmdKind K = wbg::CmdKind(Gd.CmdKind);
			Action(K == wbg::CmdKind::BuildStation ? FName(TEXT("tool_station")) : K == wbg::CmdKind::BuildDepot ? FName(TEXT("tool_depot")) : FName(TEXT("tool_track")));
			return true;
		}
		if (T.OnHintLine() && !Ti.depot && !Ti.station) { Action(TEXT("tool_track")); return true; }     // the dotted way: the Track tool
	}
	if (Ti.depot) { OpenPanel(EWbPanel::Depot, Ti.depot); return true; }
	if (Ti.station) { OpenPanel(EWbPanel::Station, Ti.station); return true; }
	if (const uint32 Wk = CoreSim->works_at(T.HoverTile.X, T.HoverTile.Y)) { OpenPanel(EWbPanel::Works, Wk); return true; }     // 2a ui-panels: a camp or a sawmill
	if (Ti.house && Ti.town) { Action(FName(*FString::Printf(TEXT("open_town_%u"), Ti.town))); return true; }     // game-age 2b: a house: its town's card (ui-age's open_town_<id>)
	return false;
}

void UWbGame::Action(FName Id)
{
	if (UWbAudio::OnAction(this, Id)) { return; }
	const FString S = Id.ToString();
	if (S == TEXT("age_continue") && HudPtr) { HudPtr->AgeCard(false); }     // ui-alive: the chain's "the age is done, play on" closes the age's card too
	if (HudPtr && S.StartsWith(TEXT("stock_")) && HudPtr->StockAction(S)) { return; }     // n4-stock: the stock panel, pins
	if (ChainPtr && ChainPtr->Action(S)) { return; }     // 2a: works, research, full load, news, sandbox
	if (FWbSaveUi::Action(this, S)) { return; }     // 2b ui-age: the screen of saves (Ui/WbSaveUi.h)
	FWbTools& T = *ToolsPtr;
	auto Pick = [&](EWbTool Tool) { T.SetTool(T.GetTool() == Tool && !T.IsRemove() ? EWbTool::None : Tool); };
	if (S.StartsWith(TEXT("card_")) || S.StartsWith(TEXT("sig_"))) { if (Signals && Signals->Action(S)) { return; } }     // 1c: signal tool, cards' actions
		if (S == TEXT("group_rail")) { T.SetTool(FWbTools::GroupOf(T.GetTool()) == 0 && T.GetTool() != EWbTool::None ? EWbTool::None : EWbTool::Track); }
	else if (S == TEXT("group_land")) { T.SetTool(FWbTools::GroupOf(T.GetTool()) == 1 ? EWbTool::None : EWbTool::Raise); }
	else if (S == TEXT("group_train")) { T.SetTool(T.GetTool() == EWbTool::Train ? EWbTool::None : EWbTool::Train); }
	else if (S == TEXT("tool_track")) { if (T.IsRemove()) { T.SetRemove(false); } Pick(EWbTool::Track); }
	else if (S == TEXT("tool_bridge")) { const bool bRem = T.IsRemove(); T.SetTool(EWbTool::Bridge); T.SetRemove(bRem); }
	else if (S == TEXT("tool_tunnel")) { const bool bRem = T.IsRemove(); T.SetTool(EWbTool::Tunnel); T.SetRemove(bRem); }
	else if (S == TEXT("tool_remove")) { T.SetRemove(!T.IsRemove()); }
	else if (S == TEXT("tool_raise")) { Pick(EWbTool::Raise); }
	else if (S == TEXT("tool_lower")) { Pick(EWbTool::Lower); }
	else if (S == TEXT("tool_train")) { if (T.IsRemove() && T.GetTool() == EWbTool::Train) { T.SetRemove(false); } else { Pick(EWbTool::Train); } }
	else if (S == TEXT("tool_station")) { const bool bRem = T.IsRemove(); T.SetTool(T.GetTool() == EWbTool::Station && !bRem ? EWbTool::None : EWbTool::Station); T.SetRemove(bRem && T.GetTool() == EWbTool::Station); }
	else if (S == TEXT("tool_depot")) { const bool bRem = T.IsRemove(); T.SetTool(T.GetTool() == EWbTool::Depot && !bRem ? EWbTool::None : EWbTool::Depot); T.SetRemove(bRem && T.GetTool() == EWbTool::Depot); }
	else if (S == TEXT("tool_signal")) { const bool bRem = T.IsRemove(); T.SetTool(T.GetTool() == EWbTool::Signal && !bRem ? EWbTool::None : EWbTool::Signal); T.SetRemove(bRem && T.GetTool() == EWbTool::Signal); if (T.GetTool() == EWbTool::Signal && !bRem) { T.bSuggest = false; } }     // 1c
	else if (S == TEXT("tool_turn")) { T.Turn(); }
	else if (S == TEXT("trains")) { if (Panel == EWbPanel::TrainList) { ClosePanel(); } else { OpenPanel(EWbPanel::TrainList, 0); } }
	else if (S == TEXT("dock_close")) { ClosePanel(); }
	else if (S.StartsWith(TEXT("open_train_"))) { OpenPanel(EWbPanel::Train, uint32(FCString::Atoi(*S.RightChop(11)))); }
	else if (S.StartsWith(TEXT("open_station_"))) { OpenPanel(EWbPanel::Station, uint32(FCString::Atoi(*S.RightChop(13)))); }
	else if (S.StartsWith(TEXT("log_go_")) && Rig && ChainPtr)     // s3c: a log line that names a place: the camera there
	{
		const int32 I = FCString::Atoi(*S.RightChop(7));
		const TArray<FWbLogLine>& Lg = ChainPtr->Log();
		if (Lg.IsValidIndex(I) && Lg[I].bPlace) { Rig->Target().Focus.X = Lg[I].Place.X; Rig->Target().Focus.Y = Lg[I].Place.Y; }
	}
	else if (S.StartsWith(TEXT("pin_go_")) && Rig && HudPtr)     // 3b: a guide pin at the screen's edge: the camera there
	{
		const int32 I = FCString::Atoi(*S.RightChop(7));
		FVector At;
		if (HudPtr->GuidePinAt(I, At)) { Rig->Target().Focus.X = At.X; Rig->Target().Focus.Y = At.Y; }
	}
	else if (S.StartsWith(TEXT("pit_go_")) && Rig)     // step 3 round 2: a new clay pit's mark at the screen's edge: the camera there
	{
		TArray<FString> P; S.RightChop(7).ParseIntoArray(P, TEXT("_"));
		if (P.Num() == 2) { Rig->Target().Focus.X = FCString::Atod(*P[0]); Rig->Target().Focus.Y = FCString::Atod(*P[1]); }
	}
	else if (S.StartsWith(TEXT("open_works_"))) { OpenPanel(EWbPanel::Works, uint32(FCString::Atoi(*S.RightChop(11)))); }     // 2a ui-panels
	else if (S == TEXT("link_station")) { if (T.GetTool() != EWbTool::Station || T.IsRemove()) { T.SetRemove(false); T.SetTool(EWbTool::Station); } }     // 2b ui-age: a card's missing station is the button for it
	else if (S.StartsWith(TEXT("open_town_"))) { OpenPanel(EWbPanel::Town, uint32(FCString::Atoi(*S.RightChop(10)))); }     // 2b ui-age: a town's card
	else if (S.StartsWith(TEXT("open_depot_"))) { OpenPanel(EWbPanel::Depot, uint32(FCString::Atoi(*S.RightChop(11)))); }
	else if (S.StartsWith(TEXT("depot_sel_"))) { DepotSel = uint32(FCString::Atoi(*S.RightChop(10))); }
	else if (S == TEXT("depot_new")) { bBuyList = !bBuyList; }
	else if (S.StartsWith(TEXT("buy_")))
	{
		wbg::Cmd C; C.kind = wbg::CmdKind::BuyVehicle; C.id = PanelId; C.target = uint32(FCString::Atoi(*S.RightChop(4)));
		const wbg::Result R = PanelExec(C);
		if (R.ok && R.train) { DepotSel = R.train; }
	}
	else if (S == TEXT("depot_go") || S == TEXT("train_go"))
	{
		const uint32 Id = S == TEXT("depot_go") ? DepotSel : PanelId;
		wbg::Cmd C; C.kind = wbg::CmdKind::StartStopTrain; C.id = Id; C.flag = !CoreSim->train(Id).stopped;
		PanelExec(C);
	}
	else if (S == TEXT("depot_sell") || S == TEXT("depot_sell_last"))
	{
		wbg::Cmd C; C.kind = wbg::CmdKind::SellVehicle; C.id = DepotSel; C.flag = S == TEXT("depot_sell_last");
		const wbg::Result R = PanelExec(C);
		if (R.ok && !CoreSim->train(DepotSel).id) { DepotSel = 0; }
	}
	else if (S == TEXT("depot_clone") || S == TEXT("train_clone"))
	{
		wbg::Cmd C; C.kind = wbg::CmdKind::CloneTrain; C.id = S == TEXT("depot_clone") ? DepotSel : PanelId; C.target = 0;
		// A train on the line is cloned into a depot of its orders, else the first depot (TTD clones into the depot
		// the clone tool is used in).
		if (!CoreSim->train(C.id).depot)
		{
			for (const wbg::Order& O : CoreSim->orders(C.id)) { if (O.kind == wbg::OrderKind::Depot && !C.target) { C.target = O.target; } }
			const std::vector<wbg::DepotView> Ds = CoreSim->depots();
			if (!C.target && Ds.size() > 0) { C.target = Ds[0].id; }
		}
		const wbg::Result R = PanelExec(C);
		if (R.ok && R.train && S == TEXT("depot_clone")) { DepotSel = R.train; }
		else if (R.ok && R.train) { HudPtr->Toast(FString::Printf(TEXT("Train %u is in the depot"), R.train), 2.0f); }
		if (R.ok && R.train && ChainPtr && (ChainPtr->Guide().Step == FName(TEXT("second_train")) || ChainPtr->Guide().PayStep == FName(TEXT("second_train")))) { ChainPtr->GuidedCopyV = R.train; }     // s3b-game-c: the copy the guide led to
	}
	else if (S == TEXT("depot_open")) { if (DepotSel) { OpenPanel(EWbPanel::Train, DepotSel); } }
	else if (S == TEXT("train_turn")) { wbg::Cmd C; C.kind = wbg::CmdKind::TurnRound; C.id = PanelId; PanelExec(C); }
	else if (S == TEXT("train_depot")) { wbg::Cmd C; C.kind = wbg::CmdKind::SendToDepot; C.id = PanelId; PanelExec(C); }
	else if (S == TEXT("train_follow")) { bFollow = !bFollow; }
	else if (S == TEXT("order_add")) { if (Panel == EWbPanel::Train) { T.SetTool(T.GetTool() == EWbTool::Pick ? EWbTool::None : EWbTool::Pick); } }
	else if (S == TEXT("order_del"))
	{
		const int32 N = int32(CoreSim->orders(PanelId).size());
		if (N > 0)
		{
			wbg::Cmd C; C.kind = wbg::CmdKind::RemoveOrder; C.id = PanelId; C.index = SelOrder >= 0 && SelOrder < N ? SelOrder : N - 1;
			if (PanelExec(C).ok) { SelOrder = FMath::Min(SelOrder, N - 2); }
		}
	}
	else if (S == TEXT("order_skip")) { wbg::Cmd C; C.kind = wbg::CmdKind::SkipOrder; C.id = PanelId; C.index = -1; PanelExec(C); }
	else if (S == TEXT("order_nonstop"))
	{
		const std::vector<wbg::Order> O = CoreSim->orders(PanelId);
		if (SelOrder >= 0 && SelOrder < int32(O.size()))
		{
			wbg::Cmd C; C.kind = wbg::CmdKind::SetOrderNonStop; C.id = PanelId; C.index = SelOrder; C.flag = !O[SelOrder].non_stop;
			PanelExec(C);
		}
		else { HudPtr->Toast(TEXT("Pick an order line first."), 1.8f); }
	}
	else if (S.StartsWith(TEXT("order_nonstop_")))     // 2a ui-panels: the flag on an order row, toggled in place
	{
		const std::vector<wbg::Order> O = CoreSim->orders(PanelId);
		const int32 I = FCString::Atoi(*S.RightChop(14));
		if (Panel == EWbPanel::Train && I >= 0 && I < int32(O.size()) && O[I].kind == wbg::OrderKind::Station)
		{
			wbg::Cmd C; C.kind = wbg::CmdKind::SetOrderNonStop; C.id = PanelId; C.index = I; C.flag = !O[I].non_stop;
			PanelExec(C);
		}
	}
	else if (S.StartsWith(TEXT("order_sel_"))) { const int32 I = FCString::Atoi(*S.RightChop(10)); SelOrder = SelOrder == I ? -1 : I; }
	else if (S == TEXT("station_rename")) { bRenaming = true; RenameText = StationName(PanelId); if (Root.IsValid()) { FSlateApplication::Get().SetKeyboardFocus(Root); } }
	else if (S == TEXT("rename_ok"))
	{
		wbg::Cmd C; C.kind = wbg::CmdKind::RenameStation; C.id = PanelId; C.text = TCHAR_TO_UTF8(*RenameText.TrimStartAndEnd());
		if (PanelExec(C).ok) { bRenaming = false; }
	}
	else if (S == TEXT("rename_cancel")) { bRenaming = false; }
	else if (S.StartsWith(TEXT("bridge_kind_"))) { ToolsPtr->BridgeKind = uint8(FMath::Clamp(FCString::Atoi(*S.RightChop(12)), 0, 2));     /* step 4a: 2 the concrete viaduct */ if (ToolsPtr->GetTool() != EWbTool::Bridge) { ToolsPtr->SetTool(EWbTool::Bridge); } ToolsPtr->Invalidate(); }     // step 3: the bridge tool's kind
	else if (S == TEXT("undo")) { Undo(); }
	else if (S == TEXT("redo")) { Redo(); }
	else if (S == TEXT("speed_0")) { SetSpeed(0); }
	else if (S == TEXT("speed_1")) { SetSpeed(1); }
	else if (S == TEXT("speed_4")) { SetSpeed(4); }
	else if ((S == TEXT("newmap") || S == TEXT("menu_newmap")) && !ScriptPtr && AWbWarmup::Enabled())
	{
		AWbWorld::bPlayerMap = true;     // 3b: the player's map (camps, mines, works), script run or not
		// first-view: the new map is made behind the loading screen, then the camera eases in
		Warmup->Begin(uint64(FDateTime::UtcNow().GetTicks() % 1000000007ull), true);
	}
	else if (S == TEXT("newmap") || S == TEXT("menu_newmap"))
	{
		AWbWorld::bPlayerMap = true;     // 3b: the player's map (camps, mines, works), script run or not
		// A new seed each time: the clock picks it (the core's own generator then makes the map from it).
		NewMap(uint64(FDateTime::UtcNow().GetTicks() % 1000000007ull));
		EnterGame();
	}
	else if (S == TEXT("settings") || S == TEXT("menu_settings")) { SetScreen(Screen == EWbScreen::Settings ? ScreenBack : EWbScreen::Settings); }
	else if (S == TEXT("menu_continue"))
	{
		const bool bFirst = !bInGame;
		EnterGame();
		if (bFirst && !ScriptPtr) { Warmup->StartEase(); }     // first-view: from the title's wide view down to the game's
	}
	else if (S == TEXT("menu_explore") && bDemo)
	{
		// title-demo: the demo railway goes on as a normal game; the camera eases down from the title's view
		const bool bFirst = !bInGame;
		Warmup->EndTitle();
		EnterGame();
		if (bFirst && !ScriptPtr) { Warmup->StartEase(); }
	}
	else if (S == TEXT("menu_quit")) { FPlatformMisc::RequestExit(false); }
	else if (S == TEXT("set_close")) { SetScreen(ScreenBack); }
	else if (S.StartsWith(TEXT("set_preset_"))) { Set.Preset = FCString::Atoi(*S.RightChop(11)); ApplySettings(); SaveSettings(); }
	else if (S == TEXT("set_lang_en") || S == TEXT("set_lang_nl")) { Set.Language = S.Right(2); ApplySettings(); SaveSettings(); }
	else if (S == TEXT("set_90_on") || S == TEXT("set_90_off")) { Set.bAllow90 = S == TEXT("set_90_on"); ApplySettings(); SaveSettings(); }
	else if (S == TEXT("set_adjust_on") || S == TEXT("set_adjust_off")) { Set.bAdjustLand = S == TEXT("set_adjust_on"); ApplySettings(); SaveSettings(); }     // land adjusts
	else if (S.StartsWith(TEXT("set_scale_"))) { Set.UiScalePct = FCString::Atoi(*S.RightChop(10)); ApplySettings(); SaveSettings(); }
	else if (S.StartsWith(TEXT("age_card_open_"))) { if (HudPtr) { HudPtr->AgeCard(true, FCString::Atoi(*S.RightChop(14))); } }     // step 3: the tree's page of a closed age opens its card
	else if (S == TEXT("age_card_open") || S == TEXT("age_card_close")) { if (HudPtr) { HudPtr->AgeCard(S == TEXT("age_card_open")); } if (S == TEXT("age_card_close") && ChainPtr) { ChainPtr->Action(TEXT("age_continue")); } }     // ui-alive: the end of the age's card
	else if (S == TEXT("set_motion_on") || S == TEXT("set_motion_off")) { Set.bUiMotion = S == TEXT("set_motion_on"); SaveSettings(); }     // ui-alive: the interface's motion
	else { UE_LOG(LogWb, Warning, TEXT("LogWb: no action %s"), *S); }
}
