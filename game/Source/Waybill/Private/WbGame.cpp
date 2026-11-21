#include "WbGame.h"
#include "WbAssets.h"
#include "WbBuildFx.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbFeedback.h"
#include "WbLand.h"
#include "WbRail.h"
#include "WbScript.h"
#include "WbSky.h"
#include "WbTools.h"
#include "WbTrains.h"
#include "WbTune.h"
#include "Ui/WbHud.h"
#include "Ui/WbUiLang.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"
#include "Widgets/SLeafWidget.h"

// ------------------------------------------------------------------------------------------------ the root widget

class SWbRoot : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SWbRoot) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&, UWbGame* InGame) { Game = InGame; SetVisibility(EVisibility::Visible); }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(64.0, 64.0); }
	virtual bool SupportsKeyboardFocus() const override { return Game.IsValid() && Game->Feedback().IsOpen(); }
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
	Trains = InWorld.SpawnActor<AWbTrains>(P);
	Trains->Init(this);
	Fx = InWorld.SpawnActor<AWbBuildFx>(P);
	Fx->Init(this);
	Rig = InWorld.SpawnActor<AWbCameraRig>(P);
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
	FParse::Value(Cmd, TEXT("seed="), StartSeed);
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
		Fx->Reset();
		Rig->SetMap(CoreSim->width(), CoreSim->height());
		Rig->Place(FVector2D(CoreSim->width() * 0.5, CoreSim->height() * 0.5), -45.0, 40.0);
		SeenRevision = CoreSim->revision();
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
	delete ScriptPtr; ScriptPtr = nullptr;
	delete FeedbackPtr; FeedbackPtr = nullptr;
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
	const double T0 = FPlatformTime::Seconds();
	CoreSim->new_game(Seed, 128, 128);
	CoreSim->set_allow_90(Set.bAllow90);
	const double T1 = FPlatformTime::Seconds();
	Fx->Reset();
	Land->RebuildAll();
	Rail->RebuildAll();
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
	Rig->Place(Start, -45.0, FWbTune::Get().F(TEXT("cam.start_tiles"), 40.0f));
	SeenRevision = CoreSim->revision();
	ToolsPtr->Invalidate();
	TickDebt = 0.0;
	UE_LOG(LogWb, Display, TEXT("LogWb: new map, seed %llu: made in %.0f ms, drawn in %.0f ms"), (unsigned long long)Seed, (T1 - T0) * 1000.0, (FPlatformTime::Seconds() - T1) * 1000.0);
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
			return true;
		default:
			return false;
		}
	}
}

wbg::Result UWbGame::Exec(const wbg::Cmd& Cmd)
{
	// The build animation's ripple starts at the command's first tile (a drag's start, the first point of a land drag).
	const FVector2D Origin = (Cmd.kind == wbg::CmdKind::Raise || Cmd.kind == wbg::CmdKind::Lower) && Cmd.points.size() > 0
		? FVector2D(Cmd.points[0].x - 0.5, Cmd.points[0].y - 0.5) : FVector2D(Cmd.x, Cmd.y);
	Fx->SetNext(Origin, 1.0f, false);
	const wbg::Result R = CoreSim->exec(Cmd);
	if (R.ok && IsUndoStep(Cmd))
	{
		UndoOrigins.Add(Origin);
		if (UndoOrigins.Num() > 100) { UndoOrigins.RemoveAt(0); }
		RedoOrigins.Reset();
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: exec %d (%d,%d)-(%d,%d) piece %d points %d: %s, +%d -%d pieces, %lld"), int32(Cmd.kind), Cmd.x, Cmd.y, Cmd.x1, Cmd.y1, int32(Cmd.piece),
		int32(Cmd.points.size()), R.ok ? TEXT("ok") : UTF8_TO_TCHAR(R.text.c_str()), int32(R.pieces_added.size()), int32(R.pieces_removed.size()), (long long)R.price.total());
	RefreshView(false);
	ToolsPtr->Invalidate();
	return R;
}

bool UWbGame::Undo()
{
	// Undo plays the build animation backwards and faster: from the far end of the ripple back to where it began.
	const FVector2D Origin = UndoOrigins.Num() ? UndoOrigins.Last() : FVector2D(-1, -1);
	if (Origin.X >= 0.0) { Fx->SetNext(Origin, FWbTune::Get().F(TEXT("anim.undo_speed"), 1.8f), true); }
	const wbg::Result R = CoreSim->undo();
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
	if (bAll || C.all) { Fx->Reset(); Land->RebuildAll(); Rail->RebuildAll(); }
	else
	{
		TArray<FIntPoint> Tiles;
		Tiles.Reserve(int32(C.tiles.size()));
		for (const wbg::TileRef& T : C.tiles) { Tiles.Add(FIntPoint(T.x, T.y)); }
		// The build animation first: it compares what was drawn with what is now, and hides what it animates.
		Fx->OnChanged(Tiles);
		Land->Rebuild(Tiles);
		Rail->Rebuild(Tiles);
		Rail->RebuildStructures();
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
}

void UWbGame::SaveSettings() const { Set.Save(); }

// ------------------------------------------------------------------------------------------------ the frame

void UWbGame::StepClock(float Dt)
{
	if (Speed <= 0 || FeedbackPtr->IsOpen()) { return; }
	TickDebt += FMath::Clamp(Dt, 0.0f, 0.1f) * Speed;
	const double TickS = 1.0 / 30.0;
	int32 Steps = 0;
	while (TickDebt >= TickS && Steps < 16) { CoreSim->step(); TickDebt -= TickS; ++Steps; }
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
	if (!Dir.IsNearlyZero()) { Rig->PanKeys(Dir.GetSafeNormal(), Dt); }
}

void UWbGame::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bStarted) { return; }
	if (FrameMs.Num() < 600) { FrameMs.Add(DeltaTime * 1000.0f); } else { FrameMs[FrameAt] = DeltaTime * 1000.0f; }
	FrameAt = (FrameAt + 1) % 600;
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
	{
		const FIntPoint Vp = GEngine->GameViewport->Viewport->GetSizeXY();
		if (Vp.X > 0 && Vp.Y > 0) { ViewSize = FVector2f(Vp.X, Vp.Y); }
	}
	FeedbackPtr->Tick();
	if (ScriptPtr) { ScriptPtr->Tick(DeltaTime); }
	TickKeys(DeltaTime);
	if (Screen == EWbScreen::Menu && !bInGame) { Rig->Target().Yaw += DeltaTime * 1.5; }
	Rig->TickRig(DeltaTime, ViewSize, [this](double X, double Y) { return Land->SurfaceLevel(X / Wb::TileUU, -Y / Wb::TileUU) * Wb::LevelUU; });
	if (!FeedbackPtr->IsOpen()) { ToolsPtr->Tick(); }
	StepClock(DeltaTime);
	RefreshView(false);
	Fx->TickFx(DeltaTime);
	Trains->Draw(float(FMath::Clamp(TickDebt * 30.0, 0.0, 1.0)));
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
	if (ScriptPtr) { ScriptPtr->OnShot(Width, Height, Pixels); }
}

// ------------------------------------------------------------------------------------------------ input

bool UWbGame::OnMouse(int32 Kind, int32 Button, const FVector2f& Px, bool bCtrl, bool bShift)
{
	if (!bStarted) { return false; }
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
	// The interface first: a press on a pane is the interface's, and so is its release.
	if (HudPtr->Mouse(Kind, Button, Px)) { return true; }
	if (Screen != EWbScreen::None) { return true; }
	if (Kind == 1)
	{
		if (Button == 0) { ToolsPtr->Press(bCtrl); }
		else if (Button == 1) { bRightDrag = true; DragFrom = Px; DragMoved = 0.0f; Rig->BeginGrab(Px); }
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
		}
		else if (Button == 2) { bMiddleDrag = false; Rig->EndTurn(); }
		return true;
	}
	return false;
}

bool UWbGame::OnWheel(float Delta, const FVector2f& Px)
{
	if (!bStarted || FeedbackPtr->IsOpen()) { return true; }
	Pointer = Px;
	if (Screen != EWbScreen::None || HudPtr->WantsPointer(Px)) { return true; }
	Rig->ZoomAt(Delta, Px);
	return true;
}

bool UWbGame::OnChar(TCHAR Char)
{
	return FeedbackPtr && FeedbackPtr->Char(Char);
}

bool UWbGame::OnKey(const FKey& Key, bool bDown, bool bCtrl, bool bShift, bool bAlt, bool bRepeat)
{
	if (!bStarted) { return false; }
	bCtrlHeld = bCtrl;
	bShiftHeld = bShift;
	if (!bDown) { Held.Remove(Key); return false; }
	if (FeedbackPtr->Key(Key, bShift, bCtrl, bAlt, 0)) { return true; }
	Held.Add(Key);
	if (bRepeat) { return true; }
	if (Key == EKeys::Escape)
	{
		if (Screen == EWbScreen::Settings) { SetScreen(ScreenBack); }
		else if (Screen == EWbScreen::Menu) { if (bInGame) { SetScreen(EWbScreen::None); } }
		else if (ToolsPtr->IsDragging() || ToolsPtr->GetTool() != EWbTool::None) { ToolsPtr->Cancel(); }
		else { SetScreen(EWbScreen::Menu); }
		return true;
	}
	if (bCtrl && Key == EKeys::Z) { if (bShift) { Redo(); } else { Undo(); } return true; }
	if (bCtrl && Key == EKeys::Y) { Redo(); return true; }
	if (bCtrl && Key == EKeys::N) { Action(TEXT("newmap")); return true; }
	if (Key == EKeys::F10) { SetScreen(Screen == EWbScreen::Settings ? ScreenBack : EWbScreen::Settings); return true; }
	if (Screen != EWbScreen::None) { return true; }
	if (bCtrl || bAlt) { return false; }
	if (Key == EKeys::T) { Action(TEXT("tool_track")); }
	else if (Key == EKeys::B) { Action(TEXT("tool_bridge")); }
	else if (Key == EKeys::N) { Action(TEXT("tool_tunnel")); }
	else if (Key == EKeys::X || Key == EKeys::Delete) { Action(TEXT("tool_remove")); }
	else if (Key == EKeys::R) { Action(TEXT("tool_raise")); }
	else if (Key == EKeys::F) { Action(TEXT("tool_lower")); }
	else if (Key == EKeys::V) { Action(TEXT("tool_train")); }
	else if (Key == EKeys::G) { SetGrid(!bGrid); }
	else if (Key == EKeys::SpaceBar) { SetSpeed(Speed == 0 ? 1 : 0); }
	else if (Key == EKeys::Tab) { SetSpeed(Speed == 4 ? 1 : 4); }
	else if (Key == EKeys::One) { SetSpeed(1); }
	else if (Key == EKeys::Q) { Rig->TurnStep(-1); }
	else if (Key == EKeys::E) { Rig->TurnStep(1); }
	else if (Key == EKeys::W || Key == EKeys::A || Key == EKeys::S || Key == EKeys::D || Key == EKeys::Up || Key == EKeys::Down || Key == EKeys::Left || Key == EKeys::Right) { return true; }
	else { return false; }
	return true;
}

void UWbGame::Action(FName Id)
{
	const FString S = Id.ToString();
	FWbTools& T = *ToolsPtr;
	auto Pick = [&](EWbTool Tool) { T.SetTool(T.GetTool() == Tool && !T.IsRemove() ? EWbTool::None : Tool); };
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
	else if (S == TEXT("undo")) { Undo(); }
	else if (S == TEXT("redo")) { Redo(); }
	else if (S == TEXT("speed_0")) { SetSpeed(0); }
	else if (S == TEXT("speed_1")) { SetSpeed(1); }
	else if (S == TEXT("speed_4")) { SetSpeed(4); }
	else if (S == TEXT("newmap") || S == TEXT("menu_newmap"))
	{
		// A new seed each time: the clock picks it (the core's own generator then makes the map from it).
		NewMap(uint64(FDateTime::UtcNow().GetTicks() % 1000000007ull));
		EnterGame();
	}
	else if (S == TEXT("settings") || S == TEXT("menu_settings")) { SetScreen(Screen == EWbScreen::Settings ? ScreenBack : EWbScreen::Settings); }
	else if (S == TEXT("menu_continue")) { EnterGame(); }
	else if (S == TEXT("menu_quit")) { FPlatformMisc::RequestExit(false); }
	else if (S == TEXT("set_close")) { SetScreen(ScreenBack); }
	else if (S.StartsWith(TEXT("set_preset_"))) { Set.Preset = FCString::Atoi(*S.RightChop(11)); ApplySettings(); SaveSettings(); }
	else if (S == TEXT("set_lang_en") || S == TEXT("set_lang_nl")) { Set.Language = S.Right(2); ApplySettings(); SaveSettings(); }
	else if (S == TEXT("set_90_on") || S == TEXT("set_90_off")) { Set.bAllow90 = S == TEXT("set_90_on"); ApplySettings(); SaveSettings(); }
	else if (S.StartsWith(TEXT("set_scale_"))) { Set.UiScalePct = FCString::Atoi(*S.RightChop(10)); ApplySettings(); SaveSettings(); }
	else { UE_LOG(LogWb, Warning, TEXT("LogWb: no action %s"), *S); }
}
