#include "Ui/WbUiSubsystem.h"
#include "WbUiGuideRead.h"
#include "WbProfile.h"
#include "Ui/WbUi.h"
#include "Ui/WbUiWorldState.h"
#include "WbBuild.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGameMode.h"
#include "WbLoading.h"
#include "MoviePlayer.h"
#include "WbRailWorld.h"
#include "WbSimBridge.h"
#include "WbTerrain.h"
#include "WbTrains.h"
#include "WbUiSimHost.h"
#include "wb/command.h"

#include "Components/SceneCaptureComponent2D.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Engine/PostProcessVolume.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "UnrealClient.h"
#include "Widgets/SLeafWidget.h"

#include <string>

namespace
{
// A script that started a new game goes on in the new world (each world has its own subsystem).
	struct FWbScriptCarry { bool bOn = false; TArray<FString> Script; int32 At = 0; TArray<FString> Log; int32 Failed = 0; };
	FWbScriptCarry GWbScriptCarry;
}

// ------------------------------------------------------------------------------------------------ the widget

class SWbUiRoot : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SWbUiRoot) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UWbUiSubsystem* InOwner)
	{
		Owner = InOwner;
		SetVisibility(EVisibility::Visible);
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(64.0, 64.0); }

	// feedback (F8): while a note is open the root takes the keyboard, so typing arrives as characters (with the
	// player's keyboard layout); the input processor still takes every key press first.
	virtual bool SupportsKeyboardFocus() const override { return Owner.IsValid() && Owner->IsFeedbackOpen(); }
	virtual FReply OnKeyChar(const FGeometry& MyGeometry, const FCharacterEvent& E) override
	{
		return Owner.IsValid() && Owner->FeedbackChar(E.GetCharacter()) ? FReply::Handled() : FReply::Unhandled();
	}

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
	{
		int32 Layer = LayerId;
		if (UWbUiSubsystem* S = Owner.Get()) { S->Paint(OutDrawElements, Layer, AllottedGeometry); }
		return Layer;
	}

	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override
	{
		const UWbUiSubsystem* S = Owner.Get();
		const FWbUi* Ui = S ? S->GetUi() : nullptr;
		if (!Ui) { return FCursorReply::Unhandled(); }
		switch (Ui->GetCursor())
		{
		case EWbCursor::Hand: return FCursorReply::Cursor(EMouseCursor::Hand);
		case EWbCursor::Move: return FCursorReply::Cursor(EMouseCursor::CardinalCross);
		case EWbCursor::Build: return FCursorReply::Cursor(EMouseCursor::Crosshairs);
		case EWbCursor::Remove: return FCursorReply::Cursor(EMouseCursor::Crosshairs);
		case EWbCursor::Why: return FCursorReply::Cursor(EMouseCursor::EyeDropper);
		case EWbCursor::Grab: return FCursorReply::Cursor(EMouseCursor::GrabHand);
		case EWbCursor::No: return FCursorReply::Cursor(EMouseCursor::SlashedCircle);
		default: return FCursorReply::Unhandled();
		}
	}

private:
	TWeakObjectPtr<UWbUiSubsystem> Owner;
};

// ------------------------------------------------------------------------------------------------ input

/**
 * Sees every mouse and key event before the game does. An event belongs to the interface when the
 * pointer is over a pane (or the interface holds the mouse); everything else goes on to the world
 * untouched, so the camera never loses a drag that started on the world and the interface never
 * reacts to one.
 */
class FWbUiInputProcessor : public IInputProcessor
{
public:
	explicit FWbUiInputProcessor(UWbUiSubsystem* InOwner) : Owner(InOwner) {}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
	virtual const TCHAR* GetDebugName() const override { return TEXT("WbUi"); }

	bool Pos(const FPointerEvent& E, FVector2f& OutDevice) const
	{
		const UWbUiSubsystem* S = Owner.Get();
		const TSharedPtr<SWidget> Root = S ? S->GetRoot() : nullptr;
		if (!Root.IsValid()) { return false; }
		const FGeometry& G = Root->GetTickSpaceGeometry();
		OutDevice = FVector2f(G.AbsoluteToLocal(E.GetScreenSpacePosition())) * G.Scale;
		return true;
	}

	static int32 Button(const FKey& Key) { return Key == EKeys::LeftMouseButton ? 0 : Key == EKeys::RightMouseButton ? 1 : Key == EKeys::MiddleMouseButton ? 2 : -1; }

	// rail (building): for UWbUiSubsystem::GetWorldPointer
	FVector2f LastDevice = FVector2f(-1000.0f, -1000.0f);
	bool bHaveDevice = false;
	bool LeftOnWorld() const { return bWorld[0]; }

	virtual bool HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& E) override
	{
		FWbUi* Ui = Owner.IsValid() ? Owner->GetUi() : nullptr;
		FVector2f P;
		if (!Ui || !Pos(E, P)) { return false; }
		if (Owner->FeedbackMouse(0, -1, P)) { return true; }     // feedback (F8)
		LastDevice = P; bHaveDevice = true;   // rail (building)
		// While a drag that began on the world is going on, the interface does not see the pointer (nothing
		// hovers while the camera is being dragged). A press that has not moved yet is still a click in the making.
		const bool bWorldHeld = bWorld[0] || bWorld[1] || bWorld[2];
		if (bWorldHeld) { PressMoved = FMath::Max(PressMoved, FVector2f::Distance(P, PressPos)); }
		Ui->In.Mouse = (bWorldHeld && PressMoved > ClickSlop) ? FVector2f(-1000.0f, -1000.0f) : P / FMath::Max(Ui->Scale, 0.01f);
		Ui->Pointer = P / FMath::Max(Ui->Scale, 0.01f);      // where it really is, for the price at the pointer while dragging
		Ui->In.bAlt = E.IsAltDown(); Ui->In.bCtrl = E.IsControlDown(); Ui->In.bShift = E.IsShiftDown();
		return false;
	}

	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& E) override
	{
		FWbUi* Ui = Owner.IsValid() ? Owner->GetUi() : nullptr;
		const int32 B = Button(E.GetEffectingButton());
		FVector2f P;
		if (!Ui || B < 0 || !Pos(E, P)) { return false; }
		if (Owner->FeedbackMouse(1, B, P)) { return true; }      // feedback (F8)
		LastDevice = P; bHaveDevice = true;   // rail (building)
		Ui->In.Mouse = P / FMath::Max(Ui->Scale, 0.01f);
		if (Ui->WantsMouse(P))
		{
			bMine[B] = true;
			Ui->In.Down[B] = true;
			Ui->In.Pressed[B] = true;
			return true;
		}
		// On the world. The press is still an edge the interface may act on (a click elsewhere closes a menu).
		Ui->In.Pressed[B] = true;
		bWorld[B] = true;
		// What is under the pointer now is what a click means, should this press turn out to be one.
		PressPos = P; PressMoved = 0.0f;
		PressThing[B] = Owner->PickAt(Ui->In.Mouse, &bPressLabel[B]);
		if (B == 1 && (!Ui->Tool.IsEmpty() || Ui->bWhyMode))
		{
			// Right-click on the world puts the tool away; the camera does not get that click.
			Ui->Back();
			bWorld[B] = false;
			bMine[B] = true;
			return true;
		}
		return false;
	}

	virtual bool HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& E) override
	{
		FWbUi* Ui = Owner.IsValid() ? Owner->GetUi() : nullptr;
		const int32 B = Button(E.GetEffectingButton());
		if (!Ui || B < 0) { return false; }
		{ FVector2f Fp; if (Pos(E, Fp) && Owner->FeedbackMouse(2, B, Fp)) { return true; } }     // feedback (F8)
		const bool bWasWorld = bWorld[B];
		bWorld[B] = false;
		FVector2f P;
		if (Pos(E, P) && !(bWorld[0] || bWorld[1] || bWorld[2])) { Ui->In.Mouse = P / FMath::Max(Ui->Scale, 0.01f); }   // the pointer is the interface's again
		// A press and a release on the world without a drag between them: a click on whatever was under the pointer.
		// The camera still gets the release: it must see its (empty) drag end.
		if (bWasWorld && PressMoved <= ClickSlop && PressThing[B] != 0) { Ui->WorldClick(PressThing[B], B, bPressLabel[B]); }
		PressThing[B] = 0;
		if (bMine[B])
		{
			bMine[B] = false;
			Ui->In.Down[B] = false;
			Ui->In.Released[B] = true;
			return true;
		}
		return false;
	}

	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& E) override { return HandleMouseButtonDownEvent(SlateApp, E); }

	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& SlateApp, const FPointerEvent& E, const FPointerEvent* Gesture) override
	{
		FWbUi* Ui = Owner.IsValid() ? Owner->GetUi() : nullptr;
		if (Ui && Owner->IsFeedbackOpen()) { return true; }     // feedback (F8): the camera keeps still under the note
		// Quality pass: Shift and the wheel during a drag raise or lower its end (docs/ui/building.md 3.3); the camera gets none of it.
		if (Ui && E.IsShiftDown() && Ui->ToolLine.bDragging && Ui->OnBuildKey && E.GetWheelDelta() != 0.0f)
		{
			Ui->OnBuildKey(E.GetWheelDelta() > 0.0f ? TEXT("raise") : TEXT("lower"));
			return true;
		}
		FVector2f P;
		if (!Ui || !Pos(E, P) || !Ui->WantsMouse(P)) { return false; }
		Ui->In.Wheel += E.GetWheelDelta();     // over a pane the wheel scrolls the pane, never the world
		return true;
	}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& E) override
	{
		FWbUi* Ui = Owner.IsValid() ? Owner->GetUi() : nullptr;
		if (!Ui) { return false; }
		if (Owner->FeedbackKey(E.GetKey(), E.IsShiftDown(), E.IsControlDown(), E.IsAltDown(), E.GetCharacter())) { return true; }     // feedback (F8)
		if (E.IsRepeat()) { return Consumed.Contains(E.GetKey()); }
		if (Ui->OnKey(E.GetKey(), E.IsControlDown(), E.IsShiftDown(), E.IsAltDown()))
		{
			Consumed.Add(E.GetKey());
			return true;
		}
		return false;
	}

	virtual bool HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& E) override
	{
		return Consumed.Remove(E.GetKey()) > 0;
	}

private:
	TWeakObjectPtr<UWbUiSubsystem> Owner;
	bool bMine[3] = { false, false, false };
	bool bWorld[3] = { false, false, false };
	static constexpr float ClickSlop = 4.0f;       // device pixels a press may wander and still be a click
	FVector2f PressPos = FVector2f::ZeroVector;
	float PressMoved = 0.0f;
	uint32 PressThing[3] = { 0, 0, 0 };
	bool bPressLabel[3] = { false, false, false };
	TSet<FKey> Consumed;
};

namespace
{
	// ui (night 3): whether the world's build tools know a tool id (AWbBuild::SupportsTool, the building engineer's),
	// asked where it exists so either branch can land first; until then the new modes' tools wait.
	template <typename TS> bool WbUiSnapped(const TS* St)
	{
		if constexpr (requires { St->bSnapped; }) { return St && St->bSnapped; }
		else { return false; }
	}
	// build-lead's ApplyFix is defined in its WbBuild.cpp, which says so with WB_BUILD_APPLYFIX in WbBuild.h; a build
	// without it links and F does nothing.
	template <typename TB> void WbUiApplyFix(TB* Build)
	{
#if defined(WB_BUILD_APPLYFIX)
		Build->ApplyFix(0);
#endif
	}
	// build-lead: double track and signals laid with the track (next on its branch): asked where they exist.
	template <typename TS> void WbUiReadTracks(const TS& St, int32& OutTracks, int32& OutSignals)
	{
		if constexpr (requires { St.Tracks; St.SignalEvery; }) { OutTracks = St.Tracks; OutSignals = St.SignalEvery; }
		else { OutTracks = 0; OutSignals = -1; }
	}
	template <typename TB> void WbUiSetTracks(TB* Build, int32 Tracks)
	{
		if constexpr (requires { Build->SetTracks(1); }) { Build->SetTracks(Tracks); }
	}
	template <typename TB> void WbUiSetSignalEvery(TB* Build, int32 Every)
	{
		if constexpr (requires { Build->SetSignalEvery(8); }) { Build->SetSignalEvery(Every); }
	}
	template <typename TB> void WbUiTurn(TB* Build)
	{
		if constexpr (requires { Build->Turn(); }) { Build->Turn(); }
	}
	template <typename TB> void WbUiToggleRoadShape(TB* Build)
	{
		if constexpr (requires { Build->ToggleRoadShape(); }) { Build->ToggleRoadShape(); }
	}
	template <typename TB> bool WbUiWorldHasTool(const TB* Build, const FString& Id)
	{
		if constexpr (requires { Build->SupportsTool(Id); }) { return Build && Build->SupportsTool(Id); }
		else { return false; }
	}
}

// ------------------------------------------------------------------------------------------------ subsystem

UWbUiSubsystem::UWbUiSubsystem() = default;
UWbUiSubsystem::~UWbUiSubsystem() = default;

void UWbUiSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	BornAt = FPlatformTime::Seconds();
	const TCHAR* Cmd = FCommandLine::Get();
	if (!GEngine || !GEngine->GameViewport || !FSlateApplication::IsInitialized() || FParse::Param(Cmd, TEXT("wbnoui"))) { return; }
	Ui = new FWbUi();
	FString ScriptFile;
	bScript = FParse::Value(Cmd, TEXT("wbuiscript="), ScriptFile);
	Ui->bCapture = bScript;       // scripted runs keep no stored layout and show every motion finished
	FString Error;
	if (!Ui->Init(Error))
	{
		UE_LOG(LogWb, Error, TEXT("LogWb: interface not started: %s"), *Error);
		delete Ui;
		Ui = nullptr;
		return;
	}
	Ui->bCapture = false;
	Ui->LiveTexture = [this](const FString& Id, int32 W, int32 H) { return LiveTextureFor(Id, W, H); };
	WS = new FWbUiWorldState();
	bPlaceCamera = GWbUiInGame;      // arrived here by "New game"
	// The renderer tells this extension the main view of every frame; world labels are projected with it.
	WS->Ext = FSceneViewExtensions::NewExtension<FWbUiViewExt>(&InWorld);
	Ui->Project = [this](const FVector& World, FVector2f& Out)
	{
		if (!WS || !WS->View.bValid || !Ui) { return false; }
		FVector2D Px;
		const bool bFront = WS->View.Project(World, Px);
		Out = FVector2f(float(Px.X), float(Px.Y)) / FMath::Max(Ui->Scale, 0.01f);
		return bFront;
	};
	Ui->OnSpeed = [this](int32 Speed)
	{
		// Pause, normal, three times, nine times. There is one simulation and the bridge owns its clock: the
		// railway, its steam and this interface all read it (integration: no second copy to keep in step).
		static const double Factor[4] = { 0.0, 1.0, 3.0, 9.0 };
		SimSpeed = FMath::Clamp(Speed, 0, 3);
		if (FWbSimBridge* Bridge = AWbGameMode::GetSim(this)) { Bridge->SetSpeed(Factor[SimSpeed]); }
	};
	Ui->OnFollow = [this](const FString& VehicleId, bool bOn)
	{
		AWbCameraPawn* Cam = AWbCameraPawn::Get(this);
		if (!Cam) { return; }
		if (!bOn) { Cam->SetFollow(TFunction<bool(FVector&)>()); return; }
		const FWbVmVehicle* V = Ui ? Ui->Model.Vehicle(VehicleId) : nullptr;
		const uint32 Train = V ? V->SimTrain : 0xFFFFFFFFu;
		TWeakObjectPtr<UWbUiSubsystem> Self(this);
		Cam->SetFollow([Self, Train, VehicleId](FVector& OutMapPos)
		{
			if (!Self.IsValid()) { return false; }
			// Night 5 ("Locate" on a train in a depot flew to 0,0 and showed a white screen): a train standing
			// in its depot is looked for at the depot; it is followed again once it drives out.
			const FWbVmVehicle* Vm = Self->Ui ? Self->Ui->Model.Vehicle(VehicleId) : nullptr;
			auto AtDepot = [&]() -> bool
			{
				if (!Vm || Vm->DepotId.IsEmpty()) { return false; }
				for (const FWbVmDepot& Dp : Self->Ui->Model.Depots)
				{
					if (Dp.Id != Vm->DepotId) { continue; }
					if (Dp.MapPos.IsNearlyZero()) { return false; }
					OutMapPos = FVector(Dp.MapPos.X, Dp.MapPos.Y, AWbCameraPawn::GroundHeight ? AWbCameraPawn::GroundHeight(Dp.MapPos.X, Dp.MapPos.Y) : 0.0);
					return true;
				}
				return false;
			};
			if (Vm && (Vm->bInDepot || !Vm->bInWorld)) { return AtDepot(); }
			// The train the player sees: the railway's engine, this frame.
			FWbRailVehicleInfo Info;
			if (!Self->TrainVehicle(Train, 0, Info) || FVector2D(Info.Position.X, Info.Position.Y).IsNearlyZero(1.0)) { return AtDepot(); }
			OutMapPos = Info.Position;
			return true;
		});
	};
	Ui->OnGoTo = [this](const FVector2f& MapM) { GoTo(MapM); };
	Ui->OnAction = [this](const FWbUiAction& Action, FString& OutProblem) { bModelDirty = true; return HandleAction(Action, OutProblem); };
	// Quality pass: the building keys go to the world's tool (docs/ui/building.md 3.3); they work mid-drag.
	Ui->OnBuildKey = [this](const FString& What)
	{
		AWbBuild* Build = AWbBuild::Get(this);
		if (!Build) { return; }
		if (What == TEXT("height")) { Build->CycleHeightMode(); }
		else if (What == TEXT("grade")) { Build->CycleGrade(); }
		else if (What == TEXT("raise")) { Build->NudgeEndLevel(+1); }
		else if (What == TEXT("lower")) { Build->NudgeEndLevel(-1); }
		else if (What == TEXT("fix")) { WbUiApplyFix(Build); }
		else if (What == TEXT("shape")) { WbUiToggleRoadShape(Build); }
		else if (What == TEXT("cancel")) { Build->Cancel(); }
		else if (What == TEXT("turn")) { WbUiTurn(Build); }
		else if (What == TEXT("tracks")) { WbUiSetTracks(Build, Ui->ToolLine.Tracks == 2 ? 1 : 2); }
		else if (What == TEXT("curves")) { Build->CycleCurveSize(); }   // night 5 (track): Shift+T
		else if (What == TEXT("signals"))
		{
			// none, every 8, every 4, every 16, none
			const int32 Now8 = Ui->ToolLine.SignalEvery;
			WbUiSetSignalEvery(Build, Now8 == 0 ? 8 : Now8 == 8 ? 4 : Now8 == 4 ? 16 : 0);
		}      // the road's shape (the track's is its option)
	};
	Ui->OnTool = [this](const FString& Tool, int32 Option) { OnToolChanged.Broadcast(Tool == TEXT("guideway") ? FString(TEXT("track")) : Tool, Tool == TEXT("guideway") ? 4 : Option); };
	// The player's settings (WbUiMenus.cpp): read for every world, applied at once when changed, and kept.
	Ui->OnSettings = [this](int32 Tab) { ApplySettings(Tab, false); SaveSettings(); };
	LoadSettings();
	ApplySettings(-1, true);
	ListSaves();
	// A saved game the simulation could not read leaves the world without one: back to the main menu over
	// Marlvale, with a sentence, instead of a game on the stand-in.
	{
		FString Named;
		const bool bPlain = !bScript || FParse::Param(Cmd, TEXT("wbplainstart"));
		const bool bNoGame = AWbGameMode::GetSim(this) == nullptr && !FParse::Param(Cmd, TEXT("wbdemo")) && !FParse::Value(Cmd, TEXT("map="), Named);
		if (bNoGame && bPlain && !GWbUiMenuFellBack)
		{
			GWbUiMenuFellBack = true;
			if (GWbUiInGame) { GWbUiNote = TEXT("That saved game could not be read: it was made by another version of the game."); }
			GWbUiInGame = false;
			Ui->bStartScreen = true;
			Travel(TEXT("map=marlvale"), FString());
		}
		if (!GWbUiNote.IsEmpty() && !bNoGame) { Ui->ScreenNote = GWbUiNote; Ui->ScreenNoteAt = 0.5; GWbUiNote.Reset(); }
	}
	Root = SNew(SWbUiRoot, this);
	GEngine->GameViewport->AddViewportWidgetContent(Root.ToSharedRef(), 100);
	Input = MakeShared<FWbUiInputProcessor>(this);
	FSlateApplication::Get().RegisterInputPreProcessor(Input);
	ShotHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &UWbUiSubsystem::OnScreenshot);
	StartSimulation();
	InstallCursors();

	if (bScript && GWbScriptCarry.bOn)
	{
		// The script travelled here with a new game: it goes on from its next line, in the running game.
		Script = GWbScriptCarry.Script; ScriptAt = GWbScriptCarry.At; ExpectLog = GWbScriptCarry.Log; ExpectFailed = GWbScriptCarry.Failed;
		GWbScriptCarry = FWbScriptCarry();
		ScriptWait = 60;
		Mode = 2;
		Ui->bDemo = false;
		Ui->bStartScreen = !GWbUiInGame;      // a new game or a load arrives in the game; the way back arrives on the main menu
		UpdateWorld();
	}
	else if (bScript)
	{
		FString Text;
		if (FFileHelper::LoadFileToString(Text, *ScriptFile)) { Text.ParseIntoArrayLines(Script, true); }
		else { UE_LOG(LogWb, Error, TEXT("LogWb: cannot read the interface script %s"), *ScriptFile); }
		IFileManager::Get().MakeDirectory(*(Wb::OutDir() / TEXT("ui")), true);
		ScriptWait = 20;
		Ui->bCapture = true;
		// A script starts from the prototype's state alone (captures compared with the HTML prototype);
		// "mode real" is the running game, "mode demo" (or "sim on") the showcase.
		Mode = 0;
		Ui->bDemo = true;
	}
	else
	{
		// Calm by default (docs/ui/design-system.md): the top bar, the build bar, a small mini-map. No window,
		// no pinned view, no news, no goal, no callout: those appear because the player did something or
		// because something happened in the simulation. The old full layout is the showcase, for stills only.
		const bool bShowcase = FParse::Param(Cmd, TEXT("wbdemo"));
		Mode = bShowcase ? 1 : 2;
		Ui->bDemo = bShowcase;
		// The game opens on the start screen, over the diorama. It is skipped when a map is named on the
		// command line (-map=, the developers' way in), with -wbnostart, and once a game has been started.
		FString NamedMap;
		Ui->bStartScreen = !bShowcase && !GWbUiInGame && !FParse::Value(Cmd, TEXT("map="), NamedMap) && !FParse::Param(Cmd, TEXT("wbnostart"));
		if (!Sim && !bShowcase) { Ui->Model.Company.bMoneyKnown = false; }
		UpdateWorld();
		// A game that was just started or loaded opens at the speed the player chose (Settings, Game).
		if (GWbUiInGame && !bShowcase) { Ui->SetSpeed(FMath::Clamp(Ui->Set.StartSpeed, 0, 2)); }
		if (bShowcase) { OpenDemoLayout(); }
	}
	// Quality pass: a load that is still under way (the world builds over its first frames) keeps the curtain up here,
	// where the movie player's screen left off, until the world says it is ready (FWbLoading::End).
	if (FWbLoading::IsActive())
	{
		const FWbLoading::FView L = FWbLoading::Read();
		Ui->bLoading = true;
		Ui->LoadingWhat = L.What;
		Ui->LoadingCaption = L.Caption;
		Ui->SetLoadingPicture(L.Picture);
		LoadingSerial = L.Serial;
		LoadingFrames = 0;
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: interface started (%s, %d icons, script %s)"), *Ui->Theme.GetThemeName(), Ui->Theme.IconNames().Num(), bScript ? *ScriptFile : TEXT("none"));
}

void UWbUiSubsystem::Deinitialize()
{
	UGameViewportClient::OnScreenshotCaptured().Remove(ShotHandle);
	if (Input.IsValid() && FSlateApplication::IsInitialized()) { FSlateApplication::Get().UnregisterInputPreProcessor(Input); }
	Input.Reset();
	if (Root.IsValid() && GEngine && GEngine->GameViewport) { GEngine->GameViewport->RemoveViewportWidgetContent(Root.ToSharedRef()); }
	Root.Reset();
	if (bScript && ScriptAt < Script.Num())
	{
		GWbScriptCarry.bOn = true; GWbScriptCarry.Script = Script; GWbScriptCarry.At = ScriptAt; GWbScriptCarry.Log = ExpectLog; GWbScriptCarry.Failed = ExpectFailed;
	}
	delete Ui;
	Ui = nullptr;
	delete WS;
	WS = nullptr;
	delete Sim;
	Sim = nullptr;
	Super::Deinitialize();
}

// ------------------------------------------------------------------------------------------------ for the world's build tools

// ui (the decades): the guideway is a tool of its own on the bar; the world's tools lay it as the track tool's fifth option.
FString UWbUiSubsystem::GetTool() const { return Ui ? (Ui->Tool == TEXT("guideway") ? FString(TEXT("track")) : Ui->Tool) : FString(); }
int32 UWbUiSubsystem::GetToolOption() const { return Ui ? (Ui->Tool == TEXT("guideway") ? 4 : Ui->ToolOption) : 0; }
void UWbUiSubsystem::SetToolCurve(int32 RadiusM, int32 SpeedKmh, int32 NeededM) { if (Ui) { Ui->ToolCurveM = RadiusM; Ui->ToolCurveKmh = SpeedKmh; Ui->ToolCurveNeedM = NeededM; } }
void UWbUiSubsystem::SetTool(const FString& Tool, int32 Option) { if (Ui) { Ui->SetTool(Tool, Option); } }
void UWbUiSubsystem::SetToolReadout(int32 Pieces, int64 Cost) { if (Ui) { Ui->ToolCount = Pieces; Ui->ToolCost = Cost; } }
bool UWbUiSubsystem::IsPointerOverUi() const { return Ui && Ui->WantsMouse(Ui->In.Mouse * Ui->Scale); }

// >>> rail (building)
bool UWbUiSubsystem::GetWorldPointer(FVector2D& OutViewportPx, bool& bOutLeftOnWorld) const
{
	const FWbUiInputProcessor* P = static_cast<const FWbUiInputProcessor*>(Input.Get());
	if (!P || !P->bHaveDevice || bUiOff) { return false; }
	OutViewportPx = FVector2D(P->LastDevice);
	bOutLeftOnWorld = P->LeftOnWorld();
	return true;
}

bool UWbUiSubsystem::GetSelectedTrain(uint32& OutTrainId) const
{
	// A vehicle's window is keyed "t<train id>" (WbUiGame.cpp); the one in front is the selection.
	const FWbWindow* Front = nullptr;
	if (!Ui || bUiOff) { return false; }
	for (const FWbWindow& Win : Ui->Windows)
	{
		if (Win.Kind == TEXT("vehicle") && !Win.bClosing && Win.Key.StartsWith(TEXT("t")) && Win.Key.Mid(1).IsNumeric() && (!Front || Win.Z > Front->Z)) { Front = &Win; }
	}
	if (!Front) { return false; }
	OutTrainId = uint32(FCString::Atoi(*Front->Key.Mid(1)));
	return true;
}

bool UWbUiSubsystem::MapToRef(const FVector2D& MapM, FVector2f& OutRefPx) const
{
	const AWbTerrain* Terrain = AWbTerrain::Get(GetWorld());
	const double Z = Terrain ? Terrain->HeightAt(MapM.X, MapM.Y) : 0.0;
	return Ui && Ui->Project && Ui->Project(Wb::ToUE(MapM.X, MapM.Y, Z), OutRefPx);
}

void UWbUiSubsystem::StepDrag()
{
	// A moment on the spot, the button goes down, the glide, a moment more, the button comes up: as a hand drags.
	const int32 Lead = 12, Tail = 16;
	if (!Input.IsValid() || !Root.IsValid()) { XDragFrame = -1; return; }
	const int32 F = XDragFrame++;
	const double U = FMath::Clamp(double(F - Lead) / FMath::Max(XDragFrames, 1), 0.0, 1.0);
	FVector2f At;
	if (MapToRef(FMath::Lerp(XDragFrom, XDragTo, U * U * (3.0 - 2.0 * U)), At)) { XMouse = At; }
	const FGeometry& G = Root->GetTickSpaceGeometry();
	const FVector2D Screen = FVector2D(G.LocalToAbsolute(FVector2f(XMouse * Ui->Scale / FMath::Max(G.Scale, 0.01f))));
	FSlateApplication& Slate = FSlateApplication::Get();
	const FModifierKeysState NoMods;
	Input->HandleMouseMoveEvent(Slate, FPointerEvent(0, Screen, Screen, TSet<FKey>(), EKeys::Invalid, 0.0f, NoMods));
	if (F == Lead) { Input->HandleMouseButtonDownEvent(Slate, FPointerEvent(0, Screen, Screen, TSet<FKey>({ EKeys::LeftMouseButton }), EKeys::LeftMouseButton, 0.0f, NoMods)); }
	if (F >= Lead + XDragFrames + Tail)
	{
		if (!XDragHold) { Input->HandleMouseButtonUpEvent(Slate, FPointerEvent(0, Screen, Screen, TSet<FKey>(), EKeys::LeftMouseButton, 0.0f, NoMods)); }   // ui: xdrag ... hold
		XDragFrame = -1;
	}
}
// <<< rail

void UWbUiSubsystem::OpenDemoLayout()
{
	// The showcase: the lines manager, the express, a pinned live view of the goods train, the Gazette's toast.
	Ui->Open(TEXT("lines"));
	Ui->Open(TEXT("vehicle"), TEXT("e3"));
	Ui->Open(TEXT("liveview"), TEXT("g7"), -1, true);
	Ui->ShowNews();
}

void UWbUiSubsystem::GoTo(const FVector2f& MapM)
{
	AWbCameraPawn* Cam = AWbCameraPawn::Get(this);
	if (!Cam) { return; }
	Cam->SetFollow(TFunction<bool(FVector&)>());
	if (Ui) { for (FWbWindow& Win : Ui->Windows) { Win.bFollow = false; } }
	FWbCamPose Pose = Cam->GetTarget();
	Pose.Look = FVector2D(MapM.X, MapM.Y);
	Pose.LookZ = TNumericLimits<double>::Lowest();
	Cam->SetTarget(Pose);
}

void UWbUiSubsystem::Paint(FSlateWindowElementList& Out, int32& Layer, const FGeometry& Geometry)
{
	WB_SCOPE(UiPaint);
	if (!Ui) { return; }
	// Quality pass: while the movie player's loading screen is up (a level loading) the interface does not paint: the
	// world it would point at is not there, and the screen is the loading screen's alone.
	if (IsMoviePlayerEnabled() && GetMoviePlayer()->IsMovieCurrentlyPlaying()) { return; }
	const FVector2f Size = FVector2f(Geometry.GetLocalSize()) * Geometry.Scale;
	if (Size.X < 320.0f || Size.Y < 200.0f) { return; }     // the first frames, before the viewport has its size
	// Slate paints after the world has ticked, the camera has moved and the viewport has set up this frame's
	// view: everything that points at the world is placed now, from that camera, and not a frame earlier.
	TRACE_CPUPROFILER_EVENT_SCOPE(WbUi_Paint);
	// Quality pass: the interface measures itself every frame (cheap: a few clock reads) and says so every 10 s, so its
	// share of the game thread is always in the log (perf-cpu's tables, docs/perf/).
	uint64 T0 = FPlatformTime::Cycles64();
	const uint64 PaintStart = T0;
	auto Lap = [&T0](double& Acc) { const uint64 T1 = FPlatformTime::Cycles64(); Acc += FPlatformTime::ToMilliseconds64(T1 - T0); T0 = T1; };
	{ TRACE_CPUPROFILER_EVENT_SCOPE(WbUi_View); RefreshView(); }
	Lap(UiCost.View);
	if (bUiOff) { return; }
	{ TRACE_CPUPROFILER_EVENT_SCOPE(WbUi_Mini); UpdateMini(); }
	Lap(UiCost.Mini);
	// What the pointer is over in the world is asked again every frame, not only when the mouse moves: when
	// the camera carries a thing out from under a still pointer, its tag goes with it.
	bool bOnLabel = false;
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(WbUi_Pick);
		Ui->HoverThing = Ui->WantsMouse(Ui->In.Mouse * Ui->Scale) ? 0 : PickAt(Ui->In.Mouse, &bOnLabel, &Ui->HoverAnchor);
		Ui->bHoverAnchor = Ui->HoverThing != 0 && !bOnLabel && !Ui->HoverAnchor.IsZero();
	}
	Lap(UiCost.Pick);
	{ TRACE_CPUPROFILER_EVENT_SCOPE(WbUi_Frame); Ui->Frame(Size.X, Size.Y, float(FApp::GetDeltaTime())); CheckAnchors(); PaintFeedback(); }
	Lap(UiCost.Frame);
	{ TRACE_CPUPROFILER_EVENT_SCOPE(WbUi_Flush); Ui->D.Flush(Out, Layer, FVector2f(Geometry.GetAbsolutePosition())); Ui->Glyphs.Upload(); }
	Lap(UiCost.Flush);
	UiCost.WorstPaint = FMath::Max(UiCost.WorstPaint, FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - PaintStart));
	++UiCost.Paints;
	UiCost.Commands += Ui->D.NumCommands();
	ReportCost();
}

void UWbUiSubsystem::ReportCost()
{
	const double Now = FPlatformTime::Seconds();
	if (UiCost.Since == 0.0) { UiCost.Since = Now; return; }
	if (Now - UiCost.Since < 10.0 || UiCost.Paints == 0) { return; }
	const double N = double(UiCost.Paints);
	const double Paint = (UiCost.View + UiCost.Mini + UiCost.Pick + UiCost.Frame + UiCost.Flush) / N, Tick = (UiCost.Sim + UiCost.World + UiCost.Live + UiCost.Rest) / FMath::Max(double(UiCost.Ticks), 1.0);
	int32 Open = 0;
	for (const FWbWindow& Win : Ui->Windows) { Open += Win.bClosing ? 0 : 1; }
	UE_LOG(LogWb, Display, TEXT("LogWb: interface: per frame %.2f ms on the game thread: paint %.2f (view %.2f, mini-map %.2f, pick %.2f, frame %.2f, flush %.2f), tick %.2f (simulation %.2f, world %.2f, live views %.2f, rest %.2f); %.0f draw commands, %d windows, %d things, demand %d, worst paint %.1f ms"),
		Paint + Tick, Paint, UiCost.View / N, UiCost.Mini / N, UiCost.Pick / N, UiCost.Frame / N, UiCost.Flush / N, Tick,
		UiCost.Sim / FMath::Max(double(UiCost.Ticks), 1.0), UiCost.World / FMath::Max(double(UiCost.Ticks), 1.0), UiCost.Live / FMath::Max(double(UiCost.Ticks), 1.0), UiCost.Rest / FMath::Max(double(UiCost.Ticks), 1.0),
		double(UiCost.Commands) / N, Open, Ui->Things.Num(), Ui->bDemand ? 1 : 0, UiCost.WorstPaint);
	if (ApplyCalls > 0)
	{
		TArray<FString> Parts;
		for (const auto& KV : ApplyLaps) { const double* Worst = ApplyLapWorst.Find(KV.Key); Parts.Add(FString::Printf(TEXT("%s %.2f (worst %.1f)"), *KV.Key, KV.Value / ApplyCalls, Worst ? *Worst : 0.0)); }
		UE_LOG(LogWb, Display, TEXT("LogWb: interface: the model read %d times in 10 s, ms each by part: %s"), ApplyCalls, *FString::Join(Parts, TEXT(", ")));
		ApplyLaps.Reset(); ApplyLapWorst.Reset(); ApplyCalls = 0;
	}
	LastCost = UiCost;
	UiCost = FCostAcc();
	UiCost.Since = Now;
}

void UWbUiSubsystem::FillSampleToolLine(bool bRefused)
{
	FWbUi::FWbToolLine& L = Ui->ToolLine;
	L = FWbUi::FWbToolLine();
	L.bOn = true; L.bDragging = true; L.LengthM = 320.0; L.GradeTiles = 1; L.EndNudge = 0;
	const auto Ground = [](float D) { const float T = FMath::Clamp(D / 320.0f, 0.0f, 1.0f); return 43.0f - 29.0f * T * T * (3.0f - 2.0f * T) - 6.0f * FMath::Exp(-FMath::Square((D - 256.0f) / 14.0f)); };
	const auto Track = [](float D) { const float Dd = D >= 232.0f && D <= 280.0f ? 256.0f : D; return 43.0f - 29.0f * Dd / 320.0f; };
	for (float D = 0.0f; D <= 320.01f; D += 8.0f)
	{
		FWbUi::FWbToolProfilePt Pt;
		Pt.D = D; Pt.Ground = Ground(D); Pt.Track = Track(D);
		Pt.Water = D >= 240.0f && D <= 272.0f ? 12.5f : -1.0e9f;
		Pt.Layer = D > 232.0f && D <= 280.0f ? 1 : 0;
		L.Profile.Add(Pt);
	}
	L.StartM = 43.0; L.EndM = 14.0; L.RiseM = 0.0; L.FallM = 29.0; L.SteepOneIn = 11;
	const FVector2D A0(1088.0, 384.0), A1(1088.0, 704.0);
	const auto At = [&](double D, double Z) { const FVector2D P = A0 + (A1 - A0) * (D / 320.0); return Wb::ToUE(P.X, P.Y, Z); };
	auto Part = [&](uint8 K, double From, double To, double Ext, int64 Cost, const TCHAR* Label, bool bTag)
	{
		FWbUi::FWbToolPart Pt;
		Pt.Kind = K; Pt.FromM = From; Pt.ToM = To; Pt.LengthM = To - From; Pt.ExtentM = Ext; Pt.Cost = Cost; Pt.Label = Label; Pt.bTag = bTag;
		Pt.World = At(0.5 * (From + To), Track(float(0.5 * (From + To))) + 2.0);
		L.Parts.Add(Pt);
	};
	Part(0, 0, 64, 0, 800, TEXT(""), false);
	Part(2, 64, 136, 5, 2600, TEXT("Cutting · 72 m · 5 m deep"), true);
	Part(1, 136, 232, 4, 2100, TEXT("Embankment · 96 m · 4 m high"), false);
	Part(3, 232, 280, 10, 9600, TEXT("Masonry arches · 48 m · 10 m tall"), true);
	Part(0, 280, 320, 0, 500, TEXT(""), false);
	Ui->ToolCount = 40; Ui->ToolCost = 15600;
	if (bRefused)
	{
		L.Parts[3].bBad = true;
		for (FWbUi::FWbToolProfilePt& Pt : L.Profile) { Pt.bBad = Pt.D > 232.0f && Pt.D <= 280.0f; }
		L.Fixes.Add({ TEXT("F"), TEXT("Stop before the river: 29 tiles, £5,900"), 5900 });
	}
}

void UWbUiSubsystem::CopyToolLine(const FWbBuildState& St)
{
	// The line in hand, for the strip and its side profile: copied only while a linear plan is shown (a few hundred points
	// at most), so a frame with no drag costs nothing.
	FWbUi::FWbToolLine& L = Ui->ToolLine;
	// The first builds teach (docs/ui/building.md 5): a line that goes in counts, until three have.
	if (St.bLaying && !bWasLaying && Ui->Set.LineBuilds < 3) { ++Ui->Set.LineBuilds; SaveSettings(); }
	bWasLaying = St.bLaying;
	L.bDragging = St.bDragging;
	L.HeightMode = uint8(St.HeightMode);
	L.GradeTiles = St.GradeTiles;
	L.EndNudge = St.EndNudge;
	L.bRoadDirect = St.bRoadDirect;
	L.bBendLate = St.bBendLate;
	WbUiReadTracks(St, L.Tracks, L.SignalEvery);
	L.CurveSize = St.CurveSize;   // night 5 (track)
	L.bOn = St.bHasPlan && (St.Parts.Num() > 0 || St.Profile.Num() > 1);
	if (!L.bOn) { L.Parts.Reset(); L.Profile.Reset(); L.Fixes.Reset(); return; }
	L.bPlanning = St.bPlanning;
	L.LengthM = St.LengthM; L.StartM = St.StartM; L.EndM = St.EndM; L.RiseM = St.RiseM; L.FallM = St.FallM;
	L.SteepOneIn = St.SteepestOneIn;
	L.Joins = St.Joins;
	L.Parts.SetNum(St.Parts.Num(), EAllowShrinking::No);
	for (int32 i = 0; i < St.Parts.Num(); ++i)
	{
		const FWbBuildPart& S = St.Parts[i];
		FWbUi::FWbToolPart& D = L.Parts[i];
		// The interface's own numbering (FWbUi::PartColour), by name: the world's enum grows (build-lead).
		switch (S.Kind)
		{
		case EWbPartKind::Ground: D.Kind = 0; break;
		case EWbPartKind::Embankment: D.Kind = 1; break;
		case EWbPartKind::Cutting: D.Kind = 2; break;
		case EWbPartKind::Bridge: D.Kind = 3; break;
		case EWbPartKind::Tunnel: D.Kind = 4; break;
		case EWbPartKind::Crossing: D.Kind = 5; break;
		case EWbPartKind::Site: D.Kind = 6; break;
		case EWbPartKind::Road: D.Kind = 7; break;
		case EWbPartKind::Relaid: D.Kind = 8; break;
		case EWbPartKind::Cleared: D.Kind = 9; break;
		default: D.Kind = 0; break;
		}
		D.Label = S.Label; D.Why = S.Why; D.LengthM = S.LengthM; D.ExtentM = S.ExtentM; D.FromM = S.FromM; D.ToM = S.ToM;
		D.Cost = S.Cost; D.TopKmh = S.TopSpeedKmh; D.bBad = S.bBad; D.bTag = S.bTag;
		D.World = Wb::ToUE(S.MapPos.X, S.MapPos.Y, S.MapPos.Z + 2.0);
	}
	L.Profile.SetNum(St.Profile.Num(), EAllowShrinking::No);
	for (int32 i = 0; i < St.Profile.Num(); ++i)
	{
		const FWbProfilePoint& S = St.Profile[i];
		L.Profile[i] = FWbUi::FWbToolProfilePt{ S.DistM, S.GroundM, S.WaterM, S.TrackM, S.Layer, S.bBad };
	}
	L.Fixes.SetNum(St.Fixes.Num(), EAllowShrinking::No);
	for (int32 i = 0; i < St.Fixes.Num(); ++i) { L.Fixes[i] = FWbUi::FWbToolFix{ St.Fixes[i].Key, St.Fixes[i].Text, St.Fixes[i].Cost }; }
}

void UWbUiSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(Ui);
	if (!Ui) { return; }
	TRACE_CPUPROFILER_EVENT_SCOPE(WbUi_Tick);
	uint64 C0 = FPlatformTime::Cycles64();
	++Frame;
	TickFeedback();     // feedback (F8)
	{ WB_SCOPE(UiMenus); TickMenus(DeltaTime); }
	// The world's tool in hand: why its plan cannot be built, in its own words, for the strip above the bar.
	if (AWbBuild* Labels = AWbBuild::Get(this)) { Labels->bDrawLabels = false; }   // ui: the interface draws them (DrawToolProblems, the strip)
	// ui (night 3): which of the bar's tools the world can use in this build (the new modes arrive through the night).
	if (Frame % 30 == 0) { if (const AWbBuild* Build = AWbBuild::Get(this)) { for (FWbVmTool& T : Ui->Model.Tools) { if (T.Mode != TEXT("rail") && T.Mode != TEXT("shared")) { T.bReady = WbUiWorldHasTool(Build, T.Id); } } } }
	// guide (night 4): what the player built, for the first-game guide (WbUiGuideRead.h)
	if (const AWbBuild* Built = AWbBuild::Get(this)) { WbGuideReadBuild(*Ui, Built->GetState(), uint8(EWbBuildTool::Track)); }
	Ui->ToolProblems.Reset();
	Ui->ToolHint.Reset();
	Ui->ToolNote.Reset();
	if (!bToolLineSample) { Ui->ToolLine.bOn = false; }
	if (!Ui->Tool.IsEmpty())
	{
		const AWbBuild* Build = AWbBuild::Get(this);
		const FWbBuildState* St = Build ? &Build->GetState() : nullptr;
		if (St && !bToolLineSample) { CopyToolLine(*St); }
		Ui->ToolWhyNot = St && St->bHasPlan && !St->bOk && St->Problems.Num() > 0 ? St->Problems[0].Text : FString();
		if (bToolLineSample)
		{
			Ui->ToolCount = 40; Ui->ToolCost = 15600;
			if (Ui->ToolLine.Fixes.Num() > 0)
			{
				Ui->ToolWhyNot = TEXT("The river here is 2 m below the deck; a bridge over water needs 2 m of clearance.");
				Ui->ToolProblems.Add({ TEXT("The deck is too low over the river."), Ui->ToolLine.Parts[3].World });
			}
		}
		Ui->bToolJoins = St && St->bHasPlan && WbUiSnapped(St);
		if (St)
		{
			// Each problem where it is (a little above the ground of its tile), the hint, and the notes the world's own
			// labels used to carry beside the pointer.
			if (St->bHasPlan && !St->bOk)
			{
				for (const FWbBuildProblem& Pr : St->Problems) { Ui->ToolProblems.Add({ Pr.Text, Wb::ToUE(Pr.MapPos.X, Pr.MapPos.Y, Pr.MapPos.Z + 3.0) }); }
			}
			// The hint also when a plan places nothing and says no problem (a signal drag shorter than its spacing: "Drag
			// further: a signal every 8 tiles"), not only before a plan.
			Ui->ToolHint = !St->bHasPlan || (!St->bOk && St->Problems.Num() == 0) ? St->Hint : FString();
			if (St->bHasPlan && St->Items > 0)
			{
				TArray<FString> Notes;
				const auto Part = [&Notes](const TCHAR* Name, int64 V) { if (V != 0) { Notes.Add(FString::Printf(TEXT("%s %s"), Name, *WbFmt::Money(V))); } };
				if (St->CostEarth != 0 || St->CostBridge != 0 || St->CostTunnel != 0)
				{
					Part(TEXT("earthworks"), St->CostEarth);
					Part(TEXT("bridge"), St->CostBridge);
					Part(TEXT("tunnel"), St->CostTunnel);
				}
				// A platform's, a stop's or a bay's reach (core 1: a stop's plan has the same info, its 8-tile reach)
				const bool bReach = St->Tool == EWbBuildTool::Platform || Ui->Tool == TEXT("road.stop") || Ui->Tool == TEXT("road.bay");
				if (bReach && St->bOk && St->Info[0] + St->Info[1] > 0) { Notes.Add(FString::Printf(TEXT("%s houses, %s people in reach"), *WbFmt::Int(St->Info[0]), *WbFmt::Int(St->Info[1]))); }
				if (St->Tool == EWbBuildTool::Track && St->bRouteCutShort) { Notes.Add(TEXT("the route ends where it can")); }
				if (St->Tool == EWbBuildTool::Signal && St->bOk && St->StandingRoomM > 0.5)
				{
					Notes.Add(St->StandingRoomM >= 1999.0 ? FString(TEXT("room for any train to wait")) : FString::Printf(TEXT("room for a train of %d m to wait"), FMath::Max(FMath::FloorToInt32(St->StandingRoomM - 3.5), 0)));
				}
				Ui->ToolNote = FString::Join(Notes, TEXT(" \u00B7 "));
			}
		}
		// A kind of track refused for its year: say when it comes, not that a "model" is not on sale.
		const TCHAR* Kind = Ui->Tool == TEXT("guideway") ? TEXT("track_maglev") : Ui->Tool == TEXT("upgrade") ? (Ui->ToolOption == 1 ? TEXT("track_highspeed") : Ui->ToolOption == 0 ? TEXT("track_electric") : nullptr) : nullptr;
		if (Kind && !Ui->ToolWhyNot.IsEmpty())
		{
			if (const int32* From = Ui->AvailableFrom.Find(Kind); From && Ui->Model.Clock.Year < *From)
			{
				static const TCHAR* What[] = { TEXT("Overhead wires"), TEXT("High-speed track"), TEXT("A guideway") };
				const int32 W = FCString::Strcmp(Kind, TEXT("track_electric")) == 0 ? 0 : FCString::Strcmp(Kind, TEXT("track_highspeed")) == 0 ? 1 : 2;
				Ui->ToolWhyNot = FString::Printf(TEXT("%s can be built from %d."), What[W], *From);
			}
		}
	}
	auto TLap = [&C0](double& Acc) { const uint64 C1 = FPlatformTime::Cycles64(); Acc += FPlatformTime::ToMilliseconds64(C1 - C0); C0 = C1; };
	TLap(UiCost.Rest);
	{ WB_SCOPE(UiStepSim); StepSimulation(DeltaTime); }
	TLap(UiCost.Sim);
	{ WB_SCOPE(UiDemand); UpdateDemandLook(DeltaTime); }
	{ WB_SCOPE(UiWorld); UpdateWorld(); }
	TLap(UiCost.World);
	{ WB_SCOPE(UiLiveViews); UpdateLiveViews(); }
	TLap(UiCost.Live);
	++UiCost.Ticks;
	if (FilmLeft > 0 && !bShotPending)
	{
		if (FilmWait > 0) { --FilmWait; }
		else
		{
			PendingShot = FString::Printf(TEXT("%s_%03d"), *FilmName, FilmIndex++);
			bShotPending = true; bShotJpg = true;
			FScreenshotRequest::RequestScreenshot(true);
			--FilmLeft;
			FilmWait = FilmEvery - 1;
		}
	}
	if (!PerfName.IsEmpty())
	{
		PerfFrame.Add(float(FApp::GetDeltaTime() * 1000.0));
		PerfGame.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
		PerfRender.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
		PerfGpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
		if (FPlatformTime::Seconds() >= PerfUntil)
		{
			auto Stat = [](TArray<float>& V, float& Avg, float& P99)
			{
				double Sum = 0.0;
				for (float X : V) { Sum += X; }
				V.Sort();
				Avg = V.Num() > 0 ? float(Sum / V.Num()) : 0.0f;
				P99 = V.Num() > 0 ? V[FMath::Min(V.Num() - 1, int32(V.Num() * 0.99f))] : 0.0f;
			};
			float Fa, Fp, Ga, Gp, Ra, Rp, Ua, Up;
			Stat(PerfFrame, Fa, Fp); Stat(PerfGame, Ga, Gp); Stat(PerfRender, Ra, Rp); Stat(PerfGpu, Ua, Up);
			// The arrays are sorted now: the middle frame is the one a hitch or a neighbour's burst does not move.
			const float Fm = PerfFrame.Num() > 0 ? PerfFrame[PerfFrame.Num() / 2] : 0.0f, Um = PerfGpu.Num() > 0 ? PerfGpu[PerfGpu.Num() / 2] : 0.0f, Gm = PerfGame.Num() > 0 ? PerfGame[PerfGame.Num() / 2] : 0.0f;
			// The worst of it (integration, night 3): the slowest frame, the 1-in-1000, and how many frames passed 33 and 50 ms.
			const float Fx = PerfFrame.Num() > 0 ? PerfFrame.Last() : 0.0f, F999 = PerfFrame.Num() > 0 ? PerfFrame[FMath::Min(PerfFrame.Num() - 1, int32(PerfFrame.Num() * 0.999f))] : 0.0f;
			const float Gx = PerfGame.Num() > 0 ? PerfGame.Last() : 0.0f, Ux = PerfGpu.Num() > 0 ? PerfGpu.Last() : 0.0f;
			int32 Over33 = 0, Over50 = 0;
			for (float Ms : PerfFrame) { Over33 += Ms > 33.0f ? 1 : 0; Over50 += Ms > 50.0f ? 1 : 0; }
			PerfRows.Add(FString::Printf(TEXT("{\"name\":\"%s\",\"frames\":%d,\"frame_ms\":%.3f,\"frame_med_ms\":%.3f,\"frame_p99_ms\":%.3f,\"frame_p999_ms\":%.3f,\"frame_max_ms\":%.3f,\"hitches_33\":%d,\"hitches_50\":%d,\"fps\":%.1f,\"game_ms\":%.3f,\"game_med_ms\":%.3f,\"game_max_ms\":%.3f,\"render_ms\":%.3f,\"gpu_ms\":%.3f,\"gpu_med_ms\":%.3f,\"gpu_p99_ms\":%.3f,\"gpu_max_ms\":%.3f,\"live_views\":%d,\"live_every\":%d,\"live_mode\":%d,\"live_res\":%.2f}"),
				*PerfName, PerfFrame.Num(), Fa, Fm, Fp, F999, Fx, Over33, Over50, Fa > 0.0f ? 1000.0f / Fa : 0.0f, Ga, Gm, Gx, Ra, Ua, Um, Up, Ux, Lives.Num(), LiveEvery, LiveMode, LiveResolution));
			UE_LOG(LogWb, Display, TEXT("LogWb: ui perf %s"), *PerfRows.Last());
			PerfName.Reset();
			PerfFrame.Reset(); PerfGame.Reset(); PerfRender.Reset(); PerfGpu.Reset();
		}
	}
	if (bScript) { RunScript(); }
}

// ------------------------------------------------------------------------------------------------ cursors

void UWbUiSubsystem::InstallCursors()
{
	// The art kit's cursors (Content/Ui/images.bin) as hardware cursors, the 2x set on large screens.
	// Not verifiable in an offscreen capture: checked by eye on a desktop session only.
	const TSharedPtr<ICursor> Cursor = FSlateApplication::Get().GetPlatformCursor();
	if (!Cursor.IsValid() || !Cursor->IsCreateCursorFromRGBABufferSupported() || FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen"))) { return; }
	struct FMap { const TCHAR* Name; EMouseCursor::Type Type; };
	static const FMap Map[] = { { TEXT("arrow"), EMouseCursor::Default }, { TEXT("hand"), EMouseCursor::Hand }, { TEXT("move"), EMouseCursor::CardinalCross }, { TEXT("build"), EMouseCursor::Crosshairs },
		{ TEXT("why"), EMouseCursor::EyeDropper }, { TEXT("grab"), EMouseCursor::GrabHand }, { TEXT("no"), EMouseCursor::SlashedCircle } };
	const bool bLarge = GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport && GEngine->GameViewport->Viewport->GetSizeXY().Y >= 2000;
	for (const FMap& M : Map)
	{
		const FString Name = FString(TEXT("cursor_")) + M.Name + (bLarge ? TEXT("_2x") : TEXT(""));
		int32 W = 0, H = 0;
		const TArray<uint8>* Bgra = Ui->Images.Raw(Name, W, H);
		FIntPoint Hot = FIntPoint::ZeroValue;
		for (const FWbUiTheme::FImageInfo& Info : Ui->Theme.Images()) { if (Info.Name == Name) { Hot = Info.Hot; } }
		if (!Bgra || W <= 0 || H <= 0) { continue; }
		// FColor is BGRA in memory, as the file is.
		void* Handle = Cursor->CreateCursorFromRGBABuffer(reinterpret_cast<const FColor*>(Bgra->GetData()), W, H, FVector2D(double(Hot.X) / W, double(Hot.Y) / H));
		if (Handle) { Cursor->SetTypeShape(M.Type, Handle); }
	}
}

// ------------------------------------------------------------------------------------------------ stand-in simulation

void UWbUiSubsystem::StartSimulation()
{
	// One simulation (integration): on the game's map the interface reads the bridge's, which the bridge steps.
	if (FWbSimBridge* Bridge = AWbGameMode::GetSim(this))
	{
		Sim = new FWbUiSimHost();
		Bridge->AttachUi(*Sim);
		if (Sim->IsAttached())
		{
			const std::shared_ptr<const wb::Snapshot> Now = Sim->Snapshot();
			UE_LOG(LogWb, Display, TEXT("LogWb: interface: reading the game's simulation, %d trains, %d lines, %d stations"), Now ? int32(Now->trains.size()) : 0, Now && Now->map ? int32(Now->map->lines.size()) : 0, Now && Now->map ? int32(Now->map->stations.size()) : 0);
			return;
		}
		delete Sim;
		Sim = nullptr;
	}
	// STAND-IN host for when there is no game simulation (the gallery, the stand-in map): see WbUiSimHost.h.
	// rail: the content is read by the core's one loader (wb::load_content through WbReadContentFile), which knows
	// which files there are and their order; only the map is read here.
	FString Map;
	FString Dir = Wb::DataDir() / TEXT("content");
	if (!FFileHelper::LoadFileToString(Map, *(Dir / TEXT("maps") / TEXT("hollowbrook.wbmap"))))
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: interface: no simulation content under %s; showing stand-in data only"), *Dir);
		return;
	}
	Sim = new FWbUiSimHost();
	std::string Err;
	if (!Sim->Start(&WbReadContentFile, &Dir, std::string(TCHAR_TO_UTF8(*Map)), Err))
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: interface: the simulation did not start: %s"), UTF8_TO_TCHAR(Err.c_str()));
		delete Sim;
		Sim = nullptr;
		return;
	}
	const std::shared_ptr<const wb::Snapshot> S = Sim->Snapshot();
	UE_LOG(LogWb, Display, TEXT("LogWb: interface: simulation running, %d trains, %d lines, %d stations"), S ? int32(S->trains.size()) : 0, S && S->map ? int32(S->map->lines.size()) : 0, S && S->map ? int32(S->map->stations.size()) : 0);
}

void UWbUiSubsystem::StepSimulation(float DeltaTime)
{
	if (!Sim) { return; }
	static const double Factor[4] = { 0.0, 1.0, 3.0, 9.0 };
	SimDebt += double(DeltaTime) * 30.0 * Factor[FMath::Clamp(SimSpeed, 0, 3)];
	const int32 Ticks = FMath::Min(int32(SimDebt), 60);
	if (Ticks > 0)
	{
		SimDebt -= Ticks;
		Sim->Step(Ticks);
	}
	SimDebt = FMath::Min(SimDebt, 60.0);
}

// ------------------------------------------------------------------------------------------------ live views

void UWbUiSubsystem::ApplyLiveSettings(USceneCaptureComponent2D* C) const
{
	C->bCaptureEveryFrame = false;
	C->bCaptureOnMovement = false;
	C->bAlwaysPersistRenderingState = true;
	C->CaptureSource = SCS_FinalColorLDR;
	C->FOVAngle = 28.0f;
	C->MaxViewDistanceOverride = LiveMaxDistance > 0.0f ? LiveMaxDistance * 100.0f : -1.0f;
	C->ShowFlags.SetMotionBlur(false);
	C->ShowFlags.SetLensFlares(false);
	const bool bLight = LiveMode >= 1;
	// Light: the second camera gives up global illumination, reflections, fog and temporal upscaling.
	C->ShowFlags.SetLumenGlobalIllumination(!bLight);
	C->ShowFlags.SetLumenReflections(!bLight);
	C->ShowFlags.SetGlobalIllumination(!bLight);
	C->ShowFlags.SetVolumetricFog(!bLight);
	C->ShowFlags.SetScreenSpaceReflections(!bLight);
	C->ShowFlags.SetAmbientOcclusion(!bLight);
	C->ShowFlags.SetDistanceFieldAO(!bLight);
	C->ShowFlags.SetBloom(!bLight);
	C->ShowFlags.SetDepthOfField(false);
	C->ShowFlags.SetTemporalAA(!bLight);
	C->ShowFlags.SetAntiAliasing(true);
	if (LiveMode >= 2)
	{
		C->ShowFlags.SetDynamicShadows(false);
		C->ShowFlags.SetContactShadows(false);
	}
	else
	{
		C->ShowFlags.SetDynamicShadows(true);
	}
}

UTexture* UWbUiSubsystem::LiveTextureFor(const FString& VehicleId, int32 W, int32 H)
{
	UWorld* World = GetWorld();
	if (!World || W < 8 || H < 8) { return nullptr; }
	const int32 Tw = FMath::Max(16, FMath::RoundToInt(W * LiveResolution)), Th = FMath::Max(16, FMath::RoundToInt(H * LiveResolution));
	const FString Key = VehicleId + FString::Printf(TEXT("@%dx%d"), W, H);
	int32 Index = Lives.IndexOfByPredicate([&](const FLive& L) { return L.Id == Key; });
	if (Index == INDEX_NONE)
	{
		if (!LiveHost)
		{
			LiveHost = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity);
			if (!LiveHost) { return nullptr; }
			USceneComponent* RootComp = NewObject<USceneComponent>(LiveHost, TEXT("Root"));
			LiveHost->SetRootComponent(RootComp);
			RootComp->RegisterComponent();
		}
		USceneCaptureComponent2D* C = NewObject<USceneCaptureComponent2D>(LiveHost);
		C->SetupAttachment(LiveHost->GetRootComponent());
		ApplyLiveSettings(C);
		UTextureRenderTarget2D* Rt = NewObject<UTextureRenderTarget2D>(this);
		Rt->RenderTargetFormat = RTF_RGBA8_SRGB;
		Rt->ClearColor = FLinearColor(0.012f, 0.015f, 0.02f, 1.0f);
		Rt->bAutoGenerateMips = false;
		Rt->InitAutoFormat(Tw, Th);
		Rt->UpdateResourceImmediate(true);
		C->TextureTarget = Rt;
		C->RegisterComponent();
		FLive L;
		L.Id = Key; L.W = Tw; L.H = Th; L.Phase = Lives.Num();
		Index = Lives.Add(L);
		LiveCaptures.Add(C);
		LiveTargets.Add(Rt);
	}
	FLive& L = Lives[Index];
	L.LastAsked = Frame;
	if (L.W != Tw || L.H != Th)
	{
		L.W = Tw; L.H = Th;
		LiveTargets[Index]->ResizeTarget(Tw, Th);
	}
	return LiveTargets[Index];
}

void UWbUiSubsystem::UpdateLiveViews()
{
	if (!Ui) { return; }
	// A view nobody drew for a while gives its camera and target back.
	for (int32 i = Lives.Num() - 1; i >= 0; --i)
	{
		if (Frame - Lives[i].LastAsked > 120)
		{
			if (LiveCaptures[i]) { LiveCaptures[i]->DestroyComponent(); }
			Lives.RemoveAt(i); LiveCaptures.RemoveAt(i); LiveTargets.RemoveAt(i);
		}
	}
	const bool bPaused = SimSpeed == 0;
	// Budget (docs/spikes/04-pinned-viewports.md): a view renders at most every LiveEvery-th frame, and at
	// most one view renders in any frame: the visible one that has waited longest. A paused game stops
	// live-view motion, not the interface.
	int32 Pick = INDEX_NONE;
	for (int32 i = 0; i < Lives.Num(); ++i)
	{
		USceneCaptureComponent2D* C = LiveCaptures[i];
		if (!C || Frame - Lives[i].LastAsked > 2) { continue; }
		FString Id = Lives[i].Id;
		int32 AtPos = INDEX_NONE;
		if (Id.FindChar(TEXT('@'), AtPos)) { Id = Id.Left(AtPos); }
		const FWbVmVehicle* V = Ui->Model.Vehicle(Id);
		if (!V || !V->bInWorld)
		{
			// STAND-IN: a vehicle the simulation does not run yet looks at the first train that exists.
			for (const FWbVmVehicle& Other : Ui->Model.Vehicles) { if (Other.bInWorld) { V = &Other; break; } }
		}
		// A lineside photographer's three-quarter view of the engine, from the sunny side, moved to where
		// nothing stands between the lens and the train (WbUiGame.cpp, LiveEye).
		FVector Target = FVector(0.0, 0.0, 300.0), Dir = FVector::ForwardVector;
		if (V && V->bInWorld) { Target = V->WorldPos + FVector(0.0, 0.0, 230.0); Dir = V->WorldDir; }
		const FVector Eye = LiveEye(Lives[i].Id, Target, Dir, float(FApp::GetDeltaTime()));
		C->SetWorldLocationAndRotation(Eye, (Target - Eye).Rotation());
		const bool bNew = Lives[i].LastRendered == 0;
		const bool bDue = bNew || (LiveEvery >= 1 && !bPaused && Frame - Lives[i].LastRendered >= uint64(LiveEvery));
		if (!bDue || Ui->bFlatBackground) { continue; }
		if (!bLiveOnePerFrame)
		{
			Lives[i].LastRendered = Frame;
			C->CaptureScene();
		}
		else if (Pick == INDEX_NONE || Lives[i].LastRendered < Lives[Pick].LastRendered)
		{
			Pick = i;
		}
	}
	if (Pick != INDEX_NONE)
	{
		Lives[Pick].LastRendered = Frame;
		LiveCaptures[Pick]->CaptureScene();
	}
}

// ------------------------------------------------------------------------------------------------ script

void UWbUiSubsystem::OnScreenshot(int32 Width, int32 Height, const TArray<FColor>& Pixels)
{
	if (FeedbackShot(Width, Height, Pixels)) { return; }     // feedback (F8)
	if (bThumbPending) { bThumbPending = false; if (!ThumbFor.IsEmpty()) { WriteThumb(Width, Height, Pixels); } return; }   // a saved game's picture
	if (!bShotPending) { return; }
	bShotPending = false;
	TArray<FColor> Opaque(Pixels);
	for (FColor& C : Opaque) { C.A = 255; }
	TArray64<uint8> Data;
	if (bShotJpg) { FImageUtils::CompressImage(Data, TEXT("jpg"), FImageView(Opaque.GetData(), Width, Height), 86); }
	else { FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Opaque.GetData(), Opaque.Num()), Data); }
	const FString File = Wb::OutDir() / TEXT("ui") / (PendingShot + (bShotJpg ? TEXT(".jpg") : TEXT(".png")));
	FFileHelper::SaveArrayToFile(Data, *File);
	bShotJpg = false;
	if (Ui && WS)
	{
		// Beside every capture: where each world label's foot was drawn in this very picture, and where the
		// renderer's camera of the frame puts its anchor (tools/ui/ue_anchor_sheet.py cuts the picture there).
		FString Rows;
		for (const FWbUi::FAnchorDrawn& A : Ui->AnchorsDrawn)
		{
			FVector2D Truth(0.0, 0.0);
			WS->View.Project(A.World, Truth);
			const FWbWorldThing* T = Ui->Thing(A.Thing);
			Rows += FString::Printf(TEXT("%s|%u|%.0f|%.0f|%.3f|%.3f\n"), T ? *T->Text : TEXT("?"), A.Thing, A.Drawn.X, A.Drawn.Y, Truth.X, Truth.Y);
		}
		FFileHelper::SaveStringToFile(Rows, *(Wb::OutDir() / TEXT("ui") / (PendingShot + TEXT(".anchors.txt"))));
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: ui shot %s (%dx%d)"), *File, Width, Height);
}

void UWbUiSubsystem::WriteProbe()
{
	// Text widths as the engine lays them out, next to Slate's own whole-pixel widths, for the same
	// strings and styles Chromium measured (tools/ui/ue_export.py writes its numbers beside this).
	FString Json = TEXT("{\"hinting\":") + FString::FromInt(Ui->Fonts.GetHinting()) + TEXT(",\"widths\":[");
	FString Slate = TEXT("],\"slate\":[");
	const TArray<FWbUiTheme::FProbeStyle>& Styles = Ui->Theme.ProbeStyles();
	for (int32 s = 0; s < Styles.Num(); ++s)
	{
		const FWbUiTheme::FProbeStyle& St = Styles[s];
		const FWbFont F = St.Family.Contains(TEXT("Semi")) ? FWbFont::Tight(St.Size, St.Spacing, St.Weight) : FWbFont::W(St.Weight, St.Size, St.Spacing);
		Json += s ? TEXT(",[") : TEXT("[");
		Slate += s ? TEXT(",[") : TEXT("[");
		for (int32 i = 0; i < Ui->Theme.ProbeText().Num(); ++i)
		{
			Json += (i ? TEXT(",") : TEXT("")) + FString::Printf(TEXT("%.3f"), Ui->Fonts.Width(Ui->Theme.ProbeText()[i], F, 1.0f));
			Slate += (i ? TEXT(",") : TEXT("")) + FString::Printf(TEXT("%.1f"), Ui->Fonts.SlateWidth(Ui->Theme.ProbeText()[i], F, 1.0f));
		}
		Json += TEXT("]");
		Slate += TEXT("]");
	}
	FFileHelper::SaveStringToFile(Json + Slate + TEXT("]}"), *(Wb::OutDir() / TEXT("ui") / FString::Printf(TEXT("probe_h%d.json"), Ui->Fonts.GetHinting())));
}

bool UWbUiSubsystem::RunCommand(const FString& Line)
{
	TArray<FString> A;
	Line.TrimStartAndEnd().ParseIntoArray(A, TEXT(" "), true);
	if (A.Num() == 0 || A[0].StartsWith(TEXT("#"))) { return true; }
	const FString& C = A[0];
	const FString Arg = A.Num() > 1 ? A[1] : FString();
	auto On = [&]() { return Arg != TEXT("off") && Arg != TEXT("0"); };
	if (C == TEXT("theme")) { Ui->Theme.SetTheme(Arg); }
	else if (C == TEXT("scale")) { Ui->SetUserScale(FCString::Atof(*Arg)); }
	else if (C == TEXT("era")) { FString E; Ui->Model.LoadStandIn(Arg, E); }
	else if (C == TEXT("bg")) { Ui->bFlatBackground = Arg != TEXT("world"); if (A.Num() > 2) { Ui->FlatColour = FWbCol::Hex(FParse::HexNumber(*A[2])); } }
	else if (C == TEXT("hud")) { Ui->bHud = On(); }
	else if (C == TEXT("capture")) { Ui->bCapture = On(); }
	else if (C == TEXT("blur")) { Ui->bBlur = On(); }
	else if (C == TEXT("shadows")) { Ui->D.bShadows = On(); }
	else if (C == TEXT("gamma")) { GWbUiGammaMode = FCString::Atoi(*Arg); }
	else if (C == TEXT("hinting")) { Ui->Fonts.SetHinting(FCString::Atoi(*Arg)); }
	else if (C == TEXT("subpixel")) { Ui->Fonts.bSubpixelLayout = On(); Ui->Fonts.SetHinting(Ui->Fonts.GetHinting()); }
	else if (C == TEXT("calib")) { Ui->bCalibration = On(); }
	else if (C == TEXT("glyphs")) { Ui->D.bOwnGlyphs = Arg != TEXT("slate"); }
	else if (C == TEXT("sim")) { SetMode(On() ? 1 : 0); }
	else if (C == TEXT("mode")) { SetMode(Arg == TEXT("real") ? 2 : Arg == TEXT("demo") ? 1 : 0); }
	else if (C == TEXT("demolayout")) { OpenDemoLayout(); }
	else if (C == TEXT("ui")) { bUiOff = !On(); }
	else if (C == TEXT("startscreen")) { Ui->bStartScreen = On(); }
	else if (C == TEXT("settings"))
	{
		// settings reset: every setting at its default, and the file gone (the start of a test of keeping them)
		if (Arg == TEXT("reset")) { Ui->Set = FWbSettings(); IFileManager::Get().Delete(*(FPaths::ProjectSavedDir() / TEXT("Ui") / TEXT("settings.script.json"))); LoadSettings(); ApplySettings(-1, false); }
	}
	else if (C == TEXT("setting") && A.Num() > 2)
	{
		// setting <name in the settings file> <value>: set and applied, as if chosen in Settings (not kept)
		if (!SetSettingByName(Arg, FCString::Atoi(*A[2]))) { UE_LOG(LogWb, Warning, TEXT("LogWb: ui script: no setting %s"), *Arg); }
	}
	else if (C == TEXT("saves") && Arg == TEXT("clear"))
	{
		// saves clear: the saved games of this checkout gone, for a test that starts from none (scripts only)
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(FWbSimBridge::SaveDir() / TEXT("*.*")), true, false);
		for (const FString& F : Files) { if (F.EndsWith(TEXT(".wbsave")) || F.EndsWith(TEXT(".json")) || F.EndsWith(TEXT(".jpg"))) { IFileManager::Get().Delete(*(FWbSimBridge::SaveDir() / F)); } }
		ListSaves();
	}
	else if (C == TEXT("screen"))
	{
		// screen main|newgame|pause|saves|save|settings[:tab]|credits|off
		FString Name = Arg, Tab;
		Arg.Split(TEXT(":"), &Name, &Tab);
		if (Name == TEXT("off")) { while (Ui->Screens.Num() > 0) { Ui->PopScreen(); } }
		else if (Name == TEXT("main")) { Ui->bStartScreen = true; Ui->MainAt = -100.0; }
		else
		{
			const EWbScreen S = Name == TEXT("newgame") ? EWbScreen::NewGame : Name == TEXT("pause") ? EWbScreen::Pause : (Name == TEXT("saves") || Name == TEXT("save")) ? EWbScreen::Saves : Name == TEXT("settings") ? EWbScreen::Settings : EWbScreen::Credits;
			Ui->bSavesSaving = Name == TEXT("save");
			if (S == EWbScreen::Settings && !Tab.IsEmpty()) { Ui->SettingsTab = FCString::Atoi(*Tab); }
			Ui->PushScreen(S);
		}
	}
	else if (C == TEXT("waitfor"))
	{
		// waitfor preview: until the county of the new game screen is made (at most a minute)
		if (Arg == TEXT("preview") && (Ui->bNgBusy || !Ui->NgPreview[0].IsValid() || !Ui->NgPreview[1].IsValid() || !Ui->NgPreview[2].IsValid() || !Ui->NgPreview[3].IsValid() || !Ui->NgPreview[4].IsValid() || !Ui->NgPreview[5].IsValid()) && ++WaitForFrames < 3600) { --ScriptAt; ScriptWait = 1; return true; }   // every card's picture
		// waitfor ingame: until a game is running (after a new game, a load, or a county made in its year; at most 8000 frames)
		if (Arg == TEXT("ingame") && (Ui->bStartScreen || Ui->bLoading || !Ui->Model.bFromSimulation) && ++WaitForFrames < 8000) { --ScriptAt; ScriptWait = 1; return true; }
		// waitfor year N: until the calendar reaches that year (at most 40000 frames)
		if (Arg == TEXT("year") && A.Num() > 2 && Ui->Model.Clock.Year < FCString::Atoi(*A[2]) && ++WaitForFrames < 40000) { --ScriptAt; ScriptWait = 1; return true; }
		// waitfor stopped: until a train sent to a depot stands in it (at most 6000 frames)
		if (Arg == TEXT("stopped") && !Ui->Model.Vehicles.ContainsByPredicate([](const FWbVmVehicle& V) { return V.bStopped; }) && ++WaitForFrames < 6000) { --ScriptAt; ScriptWait = 1; return true; }
		WaitForFrames = 0;
	}
	else if (C == TEXT("console")) { if (GEngine) { GEngine->Exec(GetWorld(), *Line.TrimStartAndEnd().Mid(8)); } }      // console <any console command>
	else if (C == TEXT("core")) { CoreCommand(A); }
	else if (C == TEXT("fps") && Arg == TEXT("free"))
	{
		// Measurements: no frame-rate smoothing (the engine's default holds a fast scene at 62 fps, which hides
		// any cost that fits under it), no cap, no vertical sync.
		if (GEngine) { GEngine->bSmoothFrameRate = false; GEngine->Exec(GetWorld(), TEXT("t.MaxFPS 0")); GEngine->Exec(GetWorld(), TEXT("r.VSync 0")); }
	}
	else if (C == TEXT("labels")) { Ui->bWorldLabels = On(); }
	else if (C == TEXT("testalert")) { if (WS) { WS->TestAlert = Arg == TEXT("off") ? FString() : Arg; } }
	else if (C == TEXT("cam"))
	{
		// cam set|to X Y Bearing Pitch Dist (map metres, compass degrees): "set" places the view, "to" lets it ease there as a player's move does.
		// cam home; cam follow <vehicle id>|off
		AWbCameraPawn* Cam = AWbCameraPawn::Get(this);
		if (Cam && (Arg == TEXT("set") || Arg == TEXT("to")) && A.Num() >= 7)
		{
			FWbCamPose Pose = Cam->GetTarget();
			Pose.Look = FVector2D(FCString::Atod(*A[2]), FCString::Atod(*A[3]));
			Pose.LookZ = TNumericLimits<double>::Lowest();
			Pose.Bearing = FCString::Atod(*A[4]); Pose.Pitch = FCString::Atod(*A[5]); Pose.Dist = FCString::Atod(*A[6]);
			if (Arg == TEXT("set")) { Cam->SetFollow(TFunction<bool(FVector&)>()); Cam->SetDirected(Pose, true); Cam->ReleaseDirected(); }
			Cam->SetTarget(Pose);
		}
		else if (Cam && Arg == TEXT("home")) { Cam->SetFollow(TFunction<bool(FVector&)>()); Cam->SetTarget(AWbCameraPawn::DefaultPose()); }
		else if (Cam && Arg == TEXT("follow") && A.Num() > 2 && Ui->OnFollow) { Ui->OnFollow(A[2], A[2] != TEXT("off")); }
	}
	else if (C == TEXT("xmouse") || C == TEXT("xmove") || C == TEXT("xpress") || C == TEXT("xrelease") || C == TEXT("xclick") || C == TEXT("xwheel") || C == TEXT("xkey"))
	{
		// The same events through the interface's input processor, as the mouse and the keyboard send them:
		// this is what decides between the interface and the world, and what makes a click of a press and a release.
		//   xmouse X Y | xmouse @town | @station | @vehicle:<id> | xmouse win:<kind> DX DY   (reference pixels, onto a thing in the world, or a point of a window)
		//   xmove DX DY
		//   xpress [r], xrelease [r], xclick [r], xwheel D, xkey Name [ctrl] [shift]
		FSlateApplication& Slate = FSlateApplication::Get();
		const TSharedPtr<SWidget> RootWidget = Root;
		if (!Input.IsValid() || !RootWidget.IsValid()) { return true; }
		const FGeometry& G = RootWidget->GetTickSpaceGeometry();
		if (C == TEXT("xmouse"))
		{
			if (Arg.StartsWith(TEXT("@")))
			{
				FString Kind = Arg.Mid(1), Key;
				Kind.Split(TEXT(":"), &Kind, &Key);
				const uint8 Type = Kind == TEXT("town") ? 0 : Kind == TEXT("station") ? 1 : Kind == TEXT("industry") ? 5 : 2;
				for (const FWbWorldThing& T : Ui->Things)
				{
					if (T.Type != Type || (!Key.IsEmpty() && T.OpenKey != Key)) { continue; }
					FVector2f At;
					// The thing itself, a little below where its label is anchored; the first one in view (clear of the HUD).
					if (!Ui->Project || !Ui->Project(T.Anchor - FVector(0.0, 0.0, 200.0), At)) { continue; }
					if (At.X < 40.0f || At.X > Ui->W - 40.0f || At.Y < Ui->TopH + 20.0f || At.Y > Ui->CardsTop - 20.0f) { continue; }
					XMouse = At;
					break;
				}
			}
			else if (Arg.StartsWith(TEXT("map:")))
			{
				// rail (building): xmouse map:<x>,<y>: a place on the map (metres), where the land is
				FString SX, SY;
				FVector2f At;
				if (Arg.Mid(4).Split(TEXT(","), &SX, &SY) && MapToRef(FVector2D(FCString::Atod(*SX), FCString::Atod(*SY)), At)) { XMouse = At; }
			}
			else if (Arg.StartsWith(TEXT("ui:")))
			{
				// xmouse ui:<name>: the middle of a named control of the frame last drawn (a button by its label, with
				// underscores for spaces; "buy"; "stock:<vehicle id>"; "line name")
				const FString Raw = Arg.Mid(3), Name = Raw.Replace(TEXT("_"), TEXT(" "));
				const FWbRect* R = Ui->Marks.Find(Raw);
				const FWbUi::FMarkSeen* Seen = Ui->MarksSeen.Find(Raw);
				if (!R) { R = Ui->Marks.Find(Name); Seen = Ui->MarksSeen.Find(Name); }
				if (R)
				{
					XMouse = FVector2f(R->X + R->W * 0.5f, R->Y + R->H * 0.5f);
					// A control the player could not click is a failed check, not a silent miss: one scrolled or cut off
					// the page (less than a quarter of it shows), or one under another pane where the pointer would be.
					// A control partly cut off is aimed at the middle of the part that shows.
					FString Why;
					if (Seen)
					{
						const float Area = R->W * R->H, ShownArea = Seen->Shown.W * Seen->Shown.H;
						if (Area > 0.0f && ShownArea < Area * 0.25f) { Why = TEXT("is off the page (scrolled or cut off)"); }
						else
						{
							if (ShownArea < Area) { XMouse = FVector2f(Seen->Shown.X + Seen->Shown.W * 0.5f, Seen->Shown.Y + Seen->Shown.H * 0.5f); }
							const uint32 Top = Ui->SurfaceAt(XMouse);
							if (Seen->Surface != 0 && Top != Seen->Surface) { Why = TEXT("is covered by another pane"); }
						}
					}
					if (!Why.IsEmpty())
					{
						UE_LOG(LogWb, Warning, TEXT("LogWb: ui script: the control '%s' %s"), *Name, *Why);
						ExpectLog.Add(FString::Printf(TEXT("FAIL  line %d: the control '%s' %s"), ScriptLine, *Name, *Why));
						++ExpectFailed;
					}
				}
				else { UE_LOG(LogWb, Warning, TEXT("LogWb: ui script: no control named '%s' on screen"), *Name); ExpectLog.Add(FString::Printf(TEXT("FAIL  line %d: no control named '%s' on screen"), ScriptLine, *Name)); ++ExpectFailed; }
			}
			else if (Arg.StartsWith(TEXT("win:")) && A.Num() > 3)
			{
				// xmouse win:<kind>[:key] DX DY: a point of a window, from its top left corner (negative DX: from its right edge)
				FString Kind = Arg.Mid(4), Key;
				Kind.Split(TEXT(":"), &Kind, &Key);
				for (const FWbWindow& Win : Ui->Windows)
				{
					if (Win.Kind != Kind || (!Key.IsEmpty() && Win.Key != Key) || Win.bClosing) { continue; }
					const float Dx = FCString::Atof(*A[2]), Dy = FCString::Atof(*A[3]);
					XMouse = FVector2f(Dx < 0.0f ? Win.X + Win.W + Dx : Win.X + Dx, Win.Y + Dy);
					break;
				}
			}
			else if (A.Num() > 2) { XMouse = FVector2f(FCString::Atof(*A[1]), FCString::Atof(*A[2])); }
		}
		if (C == TEXT("xmove") && A.Num() > 2) { XMouse += FVector2f(FCString::Atof(*A[1]), FCString::Atof(*A[2])); }      // xmove DX DY: from where the pointer is
		const FVector2D Screen = FVector2D(G.LocalToAbsolute(FVector2f(XMouse * Ui->Scale / FMath::Max(G.Scale, 0.01f))));
		const FKey Button = Arg == TEXT("r") ? EKeys::RightMouseButton : EKeys::LeftMouseButton;
		const FModifierKeysState NoMods;
		if (C == TEXT("xmouse") || C == TEXT("xmove")) { Input->HandleMouseMoveEvent(Slate, FPointerEvent(0, Screen, Screen, TSet<FKey>(), EKeys::Invalid, 0.0f, NoMods)); }
		else if (C == TEXT("xpress") || C == TEXT("xclick")) { XConsumed = Input->HandleMouseButtonDownEvent(Slate, FPointerEvent(0, Screen, Screen, TSet<FKey>({ Button }), Button, 0.0f, NoMods)); }
		if (C == TEXT("xrelease")) { Input->HandleMouseButtonUpEvent(Slate, FPointerEvent(0, Screen, Screen, TSet<FKey>(), Button, 0.0f, NoMods)); }
		else if (C == TEXT("xclick")) { XClickRelease = 2; XClickButton = Button; }      // released two frames later, as a hand does
		else if (C == TEXT("xwheel")) { XConsumed = Input->HandleMouseWheelOrGestureEvent(Slate, FPointerEvent(0, Screen, Screen, TSet<FKey>(), EKeys::MouseWheelAxis, FCString::Atof(*Arg), NoMods), nullptr); }
		else if (C == TEXT("xkey"))
		{
			const bool bCtrl = A.Contains(TEXT("ctrl")), bShift = A.Contains(TEXT("shift"));
			const FModifierKeysState Mods(bShift, false, bCtrl, false, false, false, false, false, false);
			const FKeyEvent Event(FKey(*Arg), Mods, 0, false, 0, 0);
			XConsumed = Input->HandleKeyDownEvent(Slate, Event);
			Input->HandleKeyUpEvent(Slate, Event);
		}
		if (C == TEXT("xclick")) { ScriptWait = 4; }
	}
	else if (C == TEXT("xtype"))
	{
		// feedback (F8): xtype <text>: the text typed, one character event each (underscores are spaces)
		const FString Typed = Line.TrimStartAndEnd().Mid(5).TrimStartAndEnd().Replace(TEXT("_"), TEXT(" "));
		for (TCHAR Ch : Typed) { FeedbackChar(Ch); }
	}
	else if (C == TEXT("at")) { ScriptAtSeconds = FCString::Atod(*Arg); ScriptWait = 1; }   // rail (building): at <seconds of game time>
	else if (C == TEXT("xdrag") && A.Num() > 2)
	{
		// rail (building): xdrag map:<x0>,<y0> map:<x1>,<y1> [frames]: the left button goes down on the first place of
		// the map, the pointer glides to the second over that many frames (90), and the button comes up.
		const auto Place = [](const FString& Tok, FVector2D& Out)
		{
			FString SX, SY;
			if (!Tok.RightChop(Tok.StartsWith(TEXT("map:")) ? 4 : 0).Split(TEXT(","), &SX, &SY)) { return false; }
			Out = FVector2D(FCString::Atod(*SX), FCString::Atod(*SY));
			return true;
		};
		if (Place(A[1], XDragFrom) && Place(A[2], XDragTo))
		{
			XDragFrames = A.Num() > 3 ? FMath::Max(FCString::Atoi(*A[3]), 2) : 90;
			XDragHold = A.Contains(TEXT("hold"));      // ui: the button stays down at the end, so the plan can be captured; then xrelease
			XDragFrame = 0;
			ScriptWait = XDragFrames + 12 + 16 + 6;
		}
	}
	else if (C == TEXT("mark")) { for (const FWbWindow& Win : Ui->Windows) { if (Win.Kind == Arg && !Win.bClosing) { Marked = FVector2f(Win.X, Win.Y); } } }
	else if (C == TEXT("expect")) { Expect(A); }
	else if (C == TEXT("demand") && Sim) { Sim->Submit(wb::cmd::set_demand(Arg == TEXT("on") ? 1 : 0)); }      // night 3: destinations on (core 2's rule)
	else if (C == TEXT("demandcard"))
	{
		// night 3: the card of the biggest flow of the kind on show (as a click on it would open)
		const FWbVmFlow* Biggest = nullptr;
		for (const FWbVmFlow& Fv : Ui->Flows) { if ((Fv.Cargo == TEXT("passengers")) != Ui->bDemandFreight && (!Biggest || Fv.Potential > Biggest->Potential)) { Biggest = &Fv; } }
		if (Biggest) { Ui->DemandCard = FWbUi::FDemandCard{ Biggest->From + TEXT(">") + Biggest->To, Ui->Now }; }
	}
	else if (C == TEXT("film") && A.Num() > 2)
	{
		// film <name> <frames> [every N]: a run of JPG captures, interface included, one every N frames.
		FilmName = Arg; FilmLeft = FCString::Atoi(*A[2]); FilmIndex = 0; FilmEvery = A.Num() > 3 ? FMath::Max(1, FCString::Atoi(*A[3])) : 1; FilmWait = 0;
	}
	else if (C == TEXT("anchors")) { WriteAnchors(Arg); }
	else if (C == TEXT("speed")) { Ui->SetSpeed(FCString::Atoi(*Arg)); }
	else if (C == TEXT("closeall")) { Ui->CloseAll(); }
	else if (C == TEXT("reset")) { Ui->ResetTransient(); }
	else if (C == TEXT("drag")) { Ui->ToolCount = FCString::Atoi(*Arg); }
	else if (C == TEXT("maxh")) { Ui->MaxWindowH = FCString::Atof(*Arg); }
	else if (C == TEXT("wheel")) { Ui->In.Wheel += FCString::Atof(*Arg); }
	else if (C == TEXT("open"))
	{
		// kind:key:tab:pin:x:y, everything after the kind optional (the prototype's &open= syntax)
		TArray<FString> P;
		Arg.ParseIntoArray(P, TEXT(":"), false);
		static const TCHAR* TabNames[] = { TEXT("overview"), TEXT("orders"), TEXT("cargo"), TEXT("history") };
		int32 Tab = -1;
		for (int32 i = 0; i < 4; ++i) { if (P.IsValidIndex(2) && P[2] == TabNames[i]) { Tab = i; } }
		const bool bPin = (P.IsValidIndex(3) && P[3] == TEXT("pin")) || P[0] == TEXT("liveview");
		FVector2f At;
		const bool bAt = P.IsValidIndex(5);
		if (bAt) { At = FVector2f(FCString::Atof(*P[4]), FCString::Atof(*P[5])); }
		FString Key = P.IsValidIndex(1) ? P[1] : FString();
		if (Key == TEXT("first") && Ui->Model.Vehicles.Num() > 0) { Key = Ui->Model.Vehicles[0].Id; }      // open vehicle:first
		// night 5 review scripts: open vehicle:indepot (a train in its depot), vehicle:moving (one out on its line), town:biggest
		if (P[0] == TEXT("vehicle") && (Key == TEXT("indepot") || Key == TEXT("moving") || Key == TEXT("returning")))
		{
			// returning: on its way from the line's last stop back to the first (the route bar's way back)
			auto Returning = [&](const FWbVmVehicle& V) { const FWbVmLine* L = Ui->Model.Line(V.LineId); return L && L->Stops.Num() >= 2 && V.Leg + 1 >= L->Stops.Num() && V.bLegKnown && V.LegPos > 0.15f && V.LegPos < 0.85f; };
			const FString Want = Key;
			for (int32 Pass = 0; Pass < 3 && (Key == Want); ++Pass)
			{
				// returning: on the way back first, else any heading for its first stop, else any moving
				for (const FWbVmVehicle& V : Ui->Model.Vehicles)
				{
					const bool bMoving = V.bInWorld && !V.bInDepot && V.Speed > 10 && !V.LineId.IsEmpty();
					const FWbVmLine* Ln = Ui->Model.Line(V.LineId);
					const bool bBack = Ln && Ln->Stops.Num() >= 2 && V.Leg + 1 >= Ln->Stops.Num();
					const bool bOk = Want == TEXT("indepot") ? V.bInDepot : Want == TEXT("moving") ? bMoving : Pass == 0 ? (bMoving && Returning(V)) : Pass == 1 ? (bMoving && bBack) : bMoving;
					if (bOk) { Key = V.Id; break; }
				}
				if (Want != TEXT("returning")) { break; }
			}
		}
		if (P[0] == TEXT("town") && Key == TEXT("biggest"))
		{
			int32 Most = -1;
			for (const FWbVmTown& T : Ui->Model.Towns) { if (T.bReal && T.Population > Most) { Most = T.Population; Key = T.Id; } }
		}
		if (Key == TEXT("first"))      // open station:first, town:first, industry:first, depot:first, line:first
		{
			const FWbUiModel& M = Ui->Model;
			if (P[0] == TEXT("station") && M.Stations.Num() > 0) { Key = M.Stations[0].Id; }
			for (const FWbVmStation& St : M.Stations) { if (P[0] == TEXT("station") && St.Platforms > 0) { Key = St.Id; break; } }
			if (P[0] == TEXT("town")) { for (const FWbVmTown& T : M.Towns) { if (T.bReal) { Key = T.Id; break; } } }
			if (P[0] == TEXT("industry") && M.Industries.Num() > 0) { Key = M.Industries[0].Id; }
			if (P[0] == TEXT("depot") && M.Depots.Num() > 0) { Key = M.Depots[0].Id; }
			if (P[0] == TEXT("line") && M.Lines.Num() > 0) { Key = M.Lines[0].Id; }
		}
		Ui->Open(P[0], Key, Tab, bPin, bAt ? &At : nullptr);
	}
	else if (C == TEXT("tool")) { Ui->SetTool(Arg == TEXT("none") ? FString() : Arg); }
	else if (C == TEXT("news")) { Ui->ShowNews(); }
	else if (C == TEXT("snack")) { Ui->ShowSnack(TEXT("check"), 2, TEXT("Lay track: 14 tiles"), TEXT("−£1,680"), TEXT("Undo"), TEXT("Ctrl+Z")); }
	else if (C == TEXT("why")) { const FVector2f At(926.0f, 720.0f); const FWbRect Anchor(926.0f, 690.0f, 203.0f, 24.0f); Ui->ShowWhy(Arg.IsEmpty() ? TEXT("station") : Arg, &Anchor, &At); }
	else if (C == TEXT("tip"))
	{
		// The tooltip of the second build tool, as the prototype's &show=tip.
		if (Ui->Model.Tools.Num() > 0)
		{
			const FWbVmTool& T = Ui->Model.Tools[0];
			const float BarW = 2.0f + 6.0f + 40.0f * 14 + 2.0f * 13 + 18.0f;
			const FWbRect R((Ui->W - BarW) * 0.5f + 4.0f + 42.0f + 9.0f, Ui->H - 8.0f - 44.0f, 40.0f, 40.0f);
			Ui->ShowTipNow(R, FWbTip{ T.Name, T.Key, T.Desc, TEXT("Cost|") + WbFmt::Money(T.Price) + TEXT(" per ") + T.Unit, 1 });
		}
	}
	else if (C == TEXT("mouse") && A.Num() > 2) { Ui->In.Mouse = FVector2f(FCString::Atof(*A[1]), FCString::Atof(*A[2])); }
	else if (C == TEXT("press")) { Ui->In.Down[0] = true; Ui->In.Pressed[0] = true; }
	else if (C == TEXT("release")) { Ui->In.Down[0] = false; Ui->In.Released[0] = true; }
	else if (C == TEXT("rpress")) { Ui->In.Down[1] = true; Ui->In.Pressed[1] = true; }
	else if (C == TEXT("rrelease")) { Ui->In.Down[1] = false; Ui->In.Released[1] = true; }
	else if (C == TEXT("alt")) { Ui->In.bAlt = On(); }
	else if (C == TEXT("key")) { Ui->OnKey(FKey(*Arg), false, false, false); }
	else if (C == TEXT("live"))
	{
		for (int32 i = 1; i < A.Num(); ++i)
		{
			FString K, V;
			if (!A[i].Split(TEXT("="), &K, &V)) { continue; }
			if (K == TEXT("every")) { LiveEvery = FMath::Max(0, FCString::Atoi(*V)); }
			else if (K == TEXT("mode")) { LiveMode = FCString::Atoi(*V); }
			else if (K == TEXT("res")) { LiveResolution = FMath::Clamp(FCString::Atof(*V), 0.1f, 2.0f); }
			else if (K == TEXT("dist")) { LiveMaxDistance = FCString::Atof(*V); }
			else if (K == TEXT("queue")) { bLiveOnePerFrame = V != TEXT("0"); }
		}
		for (USceneCaptureComponent2D* Cap : LiveCaptures) { if (Cap) { ApplyLiveSettings(Cap); } }
	}
	else if (C == TEXT("wait")) { ScriptWait = FMath::Max(1, FCString::Atoi(*Arg)); }
	else if (C == TEXT("shot") || C == TEXT("jshot"))
	{
		PendingShot = Arg;
		bShotPending = true;
		bShotJpg = C == TEXT("jshot");
		FScreenshotRequest::RequestScreenshot(true);
		ScriptWait = 2;
	}
	else if (C == TEXT("probe")) { WriteProbe(); }
	else if (C == TEXT("layout")) { FFileHelper::SaveStringToFile(Ui->DescribeLayout(), *(Wb::OutDir() / TEXT("ui") / (Arg + TEXT(".txt")))); }
	else if (C == TEXT("perf") && A.Num() > 2)
	{
		PerfName = Arg;
		PerfUntil = FPlatformTime::Seconds() + FCString::Atof(*A[2]);
		PerfFrame.Reset(); PerfGame.Reset(); PerfRender.Reset(); PerfGpu.Reset();
	}
	else if (C == TEXT("toolline"))
	{
		// toolline sample [refused] | toolline off: a stand-in line down a 29 m slope (cutting, bank, a bridge over a stream)
		// for review shots of the strip, the profile and the tags before the world's tool fills them in.
		bToolLineSample = Arg != TEXT("off");
		if (bToolLineSample) { FillSampleToolLine(A.Num() > 2 && A[2] == TEXT("refused")); }
		else { Ui->ToolLine = FWbUi::FWbToolLine(); }
	}
	else if (C == TEXT("curtain"))
	{
		// curtain on <picture or -> <fraction> <stage words...> | curtain off: the loading curtain over the running world (review shots).
		if (Arg == TEXT("off")) { FWbLoading::End(); Ui->bLoading = false; }
		else if (A.Num() >= 4)
		{
			const FString Pic = A[2] == TEXT("-") ? FString() : A[2].StartsWith(TEXT("era:")) ? FWbLoading::EraPicture(FCString::Atoi(*A[2].Mid(4))) : A[2];
			FWbLoading::Begin(TEXT("Marlvale, spring 1905"), FString(), Pic);
			FString Stage;
			for (int32 i = 4; i < A.Num(); ++i) { Stage += (i > 4 ? TEXT(" ") : TEXT("")) + A[i]; }
			FWbLoading::Step(*Stage, FCString::Atof(*A[3]));
			Ui->bLoading = true; Ui->LoadingWhat.Reset(); Ui->LoadingCaption.Reset();
			Ui->SetLoadingPicture(Pic);
			LoadingSerial = 0;      // not this world's load: the curtain stays until "curtain off"
		}
	}
	else if (C == TEXT("quit")) { FinishScript(); return false; }
	else { UE_LOG(LogWb, Warning, TEXT("LogWb: ui script: unknown command '%s'"), *Line); }
	return true;
}

void UWbUiSubsystem::RunScript()
{
	if (XDragFrame >= 0) { StepDrag(); }   // rail (building)
	if (ScriptAtSeconds >= 0.0)
	{
		// rail (building): the game's clock, which a recording holds until its first frame and at every cut,
		// so what a script does at a moment happens at that moment of the film.
		const AWbRailWorld* RailWorld = AWbRailWorld::Get(GetWorld());
		if (RailWorld && RailWorld->GetSimSeconds() < ScriptAtSeconds) { return; }
		ScriptAtSeconds = -1.0;
	}
	if (XClickRelease > 0 && --XClickRelease == 0 && Input.IsValid() && Root.IsValid())
	{
		const FGeometry& G = Root->GetTickSpaceGeometry();
		const FVector2D Screen = FVector2D(G.LocalToAbsolute(FVector2f(XMouse * Ui->Scale / FMath::Max(G.Scale, 0.01f))));
		Input->HandleMouseButtonUpEvent(FSlateApplication::Get(), FPointerEvent(0, Screen, Screen, TSet<FKey>(), XClickButton, 0.0f, FModifierKeysState()));
	}
	if (bShotPending || FilmLeft > 0 || !PerfName.IsEmpty() || bThumbPending || !ThumbFor.IsEmpty() || TravelIn > 0) { return; }      // the shot, the run of frames, the measurement, a save's picture or a change of world finishes first
	if (ScriptWait > 0) { --ScriptWait; return; }
	while (ScriptAt < Script.Num())
	{
		ScriptLine = ScriptAt + 1;
		const FString Line = Script[ScriptAt++];
		if (!RunCommand(Line)) { return; }
		if (ScriptWait > 0 || bShotPending || FilmLeft > 0 || !PerfName.IsEmpty()) { return; }
	}
	FinishScript();
}

void UWbUiSubsystem::FinishScript()
{
	if (!bScript) { return; }
	bScript = false;
	FFileHelper::SaveStringToFile(TEXT("[\n") + FString::Join(PerfRows, TEXT(",\n")) + TEXT("\n]\n"), *(Wb::OutDir() / TEXT("ui") / TEXT("perf.json")));
	FFileHelper::SaveStringToFile(FString::Join(Ui->Model.StandIns, TEXT("\n")) + TEXT("\n"), *(Wb::OutDir() / TEXT("ui") / TEXT("standins.txt")));
	if (ExpectLog.Num() > 0)
	{
		ExpectLog.Add(FString::Printf(TEXT("%d checks, %d failed"), ExpectLog.Num(), ExpectFailed));
		FFileHelper::SaveStringToFile(FString::Join(ExpectLog, TEXT("\n")) + TEXT("\n"), *(Wb::OutDir() / TEXT("ui") / TEXT("expect.txt")));
		UE_LOG(LogWb, Display, TEXT("LogWb: ui script: %s"), *ExpectLog.Last());
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: ui script finished"));
	FPlatformMisc::RequestExit(false);
}

bool UWbUiSubsystem::Expect(const TArray<FString>& A)
{
	// expect <what> <...>: one line of the hand test. Every line is written to expect.txt as PASS or FAIL with what was found.
	const FString What = A.Num() > 1 ? A[1] : FString(), V1 = A.Num() > 2 ? A[2] : FString(), V2 = A.Num() > 3 ? A[3] : FString();
	auto Find = [this](const FString& Spec) -> const FWbWindow*
	{
		FString Kind = Spec, Key;
		Spec.Split(TEXT(":"), &Kind, &Key);
		for (const FWbWindow& Win : Ui->Windows) { if (Win.Kind == Kind && (Key.IsEmpty() || Win.Key == Key) && !Win.bClosing) { return &Win; } }
		return nullptr;
	};
	auto OnOff = [](bool b) { return FString(b ? TEXT("on") : TEXT("off")); };
	bool bOk = false;
	FString Found;
	if (What == TEXT("open")) { bOk = Find(V1) != nullptr; Found = bOk ? TEXT("open") : TEXT("not open"); }
	else if (What == TEXT("closed")) { bOk = Find(V1) == nullptr; Found = bOk ? TEXT("closed") : TEXT("open"); }
	else if (What == TEXT("windows")) { int32 N = 0; for (const FWbWindow& Win : Ui->Windows) { N += Win.bClosing ? 0 : 1; } bOk = N == FCString::Atoi(*V1); Found = FString::FromInt(N); }
	else if (What == TEXT("tab")) { const FWbWindow* Win = Find(V1); bOk = Win && Win->Tab == FCString::Atoi(*V2); Found = Win ? FString::FromInt(Win->Tab) : FString(TEXT("no window")); }
	else if (What == TEXT("pinned")) { const FWbWindow* Win = Find(V1); bOk = Win && OnOff(Win->bPinned) == V2; Found = Win ? OnOff(Win->bPinned) : FString(TEXT("no window")); }
	else if (What == TEXT("moved"))
	{
		// expect moved <kind> DX DY: since "mark <kind>"
		const FWbWindow* Win = Find(V1);
		const float Dx = A.Num() > 3 ? FCString::Atof(*A[3]) : 0.0f, Dy = A.Num() > 4 ? FCString::Atof(*A[4]) : 0.0f;
		bOk = Win && FMath::Abs(Win->X - Marked.X - Dx) < 0.6f && FMath::Abs(Win->Y - Marked.Y - Dy) < 0.6f;
		Found = Win ? FString::Printf(TEXT("%.0f %.0f"), Win->X - Marked.X, Win->Y - Marked.Y) : FString(TEXT("no window"));
	}
	else if (What == TEXT("inside"))
	{
		// expect inside <kind>: the window is on the screen, under the top bar
		const FWbWindow* Win = Find(V1);
		bOk = Win && Win->X >= 0.0f && Win->Y >= 36.0f && Win->X + Win->W <= Ui->W + 0.5f && Win->Y + Win->H <= Ui->H + 0.5f;
		Found = Win ? FString::Printf(TEXT("%.0f %.0f %.0f %.0f on %.0f x %.0f"), Win->X, Win->Y, Win->W, Win->H, Ui->W, Ui->H) : FString(TEXT("no window"));
	}
	else if (What == TEXT("scroll")) { const FWbWindow* Win = Find(V1); bOk = Win && (V2 == TEXT("on")) == (Win->Scroll > 0.5f); Found = Win ? FString::Printf(TEXT("%.0f"), Win->Scroll) : FString(TEXT("no window")); }
	else if (What == TEXT("guide")) { Found = Ui->GuideStepId(); bOk = Found == V1; }   // guide: the step the guide shows ("none" when quiet)
	else if (What == TEXT("tool")) { Found = Ui->Tool.IsEmpty() ? FString(TEXT("none")) : Ui->Tool; bOk = Found == V1; }
	else if (What == TEXT("speed")) { Found = FString::FromInt(Ui->Model.Clock.Speed); bOk = Found == V1; }
	else if (What == TEXT("labels")) { Found = OnOff(Ui->bWorldLabels); bOk = Found == V1; }
	else if (What == TEXT("hud")) { Found = OnOff(Ui->bHud); bOk = Found == V1; }
	else if (What == TEXT("tip")) { Found = OnOff(Ui->TipVisible()); bOk = Found == V1; }
	else if (What == TEXT("why")) { Found = OnOff(Ui->WhyOpen()); bOk = Found == V1; }
	else if (What == TEXT("whymode")) { Found = OnOff(Ui->bWhyMode); bOk = Found == V1; }
	else if (What == TEXT("key")) { Found = XConsumed ? TEXT("used") : TEXT("passed"); bOk = Found == V1; }      // the last xkey, xpress or xwheel: used by the interface, or passed on to the game
	else if (What == TEXT("follow")) { const AWbCameraPawn* Cam = AWbCameraPawn::Get(this); Found = OnOff(Cam && Cam->IsFollowing()); bOk = Found == V1; }
	else if (What == TEXT("hover"))
	{
		const FWbWorldThing* T = Ui->Thing(Ui->HoverThing);
		Found = !T ? TEXT("none") : T->Type == 0 ? TEXT("town") : T->Type == 1 ? TEXT("station") : T->Type == 2 ? TEXT("vehicle") : T->Type == 5 ? TEXT("industry") : TEXT("landmark");
		bOk = Found == V1;
	}
	else if (What == TEXT("label"))
	{
		// expect label town|station|vehicle[:<id>] on|off: a label of that kind (of that one thing) is up
		FString Kind = V1, Key;
		V1.Split(TEXT(":"), &Kind, &Key);
		const uint8 Type = Kind == TEXT("town") ? 0 : Kind == TEXT("station") ? 1 : Kind == TEXT("industry") ? 5 : 2;
		bool bUp = false;
		for (const FWbWorldThing& T : Ui->Things) { bUp |= T.Type == Type && (Key.IsEmpty() || T.OpenKey == Key) && Ui->LabelShown(T.Id); }
		Found = OnOff(bUp); bOk = Found == V2;
	}
	else if (What == TEXT("mode")) { Found = Mode == 2 ? TEXT("real") : Mode == 1 ? TEXT("demo") : TEXT("stand"); bOk = Found == V1; }
	else if (What == TEXT("toasts")) { Found = FString::FromInt(Ui->NumToasts()); bOk = Found == V1; }
	// ---- the game's own numbers, as the interface holds them ----
	else if (What == TEXT("money")) { Found = FString::Printf(TEXT("%lld"), Ui->Model.Company.Balance); bOk = Found == V1; }
	else if (What == TEXT("earned")) { Found = FString::Printf(TEXT("%lld earned since the start"), Ui->Model.Company.Total.Income); bOk = (Ui->Model.Company.Total.Income > 0) == (V1 != TEXT("no")); }
	else if (What == TEXT("lines")) { Found = FString::FromInt(Ui->Model.Lines.Num()); bOk = Found == V1; }
	else if (What == TEXT("trains")) { Found = FString::FromInt(Ui->Model.Vehicles.Num()); bOk = Found == V1; }
	else if (What == TEXT("stations")) { Found = FString::FromInt(Ui->Model.Stations.Num()); bOk = Found == V1; }
	else if (What == TEXT("depots")) { Found = FString::FromInt(Ui->Model.Depots.Num()); bOk = Found == V1; }
	else if (What == TEXT("towns")) { Found = FString::FromInt(Ui->Model.Towns.Num()); bOk = Found == V1; }
	else if (What == TEXT("news")) { Found = Ui->Model.RealNews.Headline.IsEmpty() ? FString(TEXT("none")) : Ui->Model.RealNews.Headline; bOk = (!Ui->Model.RealNews.Headline.IsEmpty()) == (V1 != TEXT("no")); }
	else if (What == TEXT("stops")) { Found = Ui->Model.Lines.Num() > 0 ? FString::FromInt(Ui->Model.Lines.Last().Stops.Num()) : FString(TEXT("no line")); bOk = Found == V1; }
	else if (What == TEXT("problems")) { Found = FString::FromInt(Ui->ToolProblemsDrawn); bOk = V1.StartsWith(TEXT(">")) ? Ui->ToolProblemsDrawn > FCString::Atoi(*V1.Mid(1)) : Found == V1; }
	else if (What == TEXT("draft")) { Found = FString::FromInt(Ui->Draft.Num()); bOk = V1.StartsWith(TEXT(">")) ? Ui->Draft.Num() > FCString::Atoi(*V1.Mid(1)) : Found == V1; }
	else if (What == TEXT("lineedit")) { Found = OnOff(!Ui->LineEdit.IsEmpty()); bOk = Found == V1; }
	else if (What == TEXT("startscreen")) { Found = OnOff(Ui->bStartScreen); bOk = Found == V1; }
	// ---- the menus ----
	else if (What == TEXT("screen"))
	{
		const EWbScreen S = Ui->TopScreen();
		Found = S == EWbScreen::NewGame ? TEXT("newgame") : S == EWbScreen::Pause ? TEXT("pause") : S == EWbScreen::Saves ? (Ui->bSavesSaving ? TEXT("save") : TEXT("saves")) : S == EWbScreen::Settings ? TEXT("settings") : S == EWbScreen::Credits ? TEXT("credits") : Ui->bStartScreen ? TEXT("main") : TEXT("none");
		bOk = Found == V1;
	}
	else if (What == TEXT("setting"))
	{
		// expect setting <name in the settings file> <value>
		const FWbSettings& St = Ui->Set;
		const TMap<FString, int32> Ints = { { TEXT("scale"), St.ScalePct }, { TEXT("labels"), St.Labels }, { TEXT("shadows"), St.Shadows }, { TEXT("gi"), St.Gi }, { TEXT("cover"), St.Cover },
			{ TEXT("life"), St.Life }, { TEXT("aa"), St.Aa }, { TEXT("viewDistance"), St.ViewDist }, { TEXT("autosaveMonths"), St.AutosaveMonths }, { TEXT("units"), St.Units },
			{ TEXT("panSpeed"), St.PanPct }, { TEXT("master"), St.Master }, { TEXT("windowMode"), St.WindowMode }, { TEXT("startSpeed"), St.StartSpeed } };
		const TMap<FString, bool> Bools = { { TEXT("light"), St.bLight }, { TEXT("blur"), St.bBlur }, { TEXT("edgeScroll"), St.bEdgeScroll }, { TEXT("invertZoom"), St.bInvertZoom }, { TEXT("vsync"), St.bVSync } };
		if (const int32* I = Ints.Find(V1)) { Found = FString::FromInt(*I); }
		else if (const bool* B = Bools.Find(V1)) { Found = OnOff(*B); }
		else { Found = TEXT("no such setting"); }
		bOk = Found == V2;
	}
	else if (What == TEXT("binding")) { Found = WbKeyLabel(Ui->KeyOf(FName(*V1))); bOk = Found == V2; }      // expect binding <action> <key as a chip shows it>
	else if (What == TEXT("saves")) { Found = FString::FromInt(Ui->Saves.Num()); bOk = V1.StartsWith(TEXT(">")) ? Ui->Saves.Num() > FCString::Atoi(*V1.Mid(1)) : Found == V1; }
	else if (What == TEXT("save"))
	{
		// expect save <index, newest first> <name, underscores for spaces> [thumb]
		const int32 I = FCString::Atoi(*V1);
		const FWbSaveInfo* Sv = Ui->Saves.IsValidIndex(I) ? &Ui->Saves[I] : nullptr;
		Found = Sv ? Sv->Name + TEXT(" | ") + Sv->Date + TEXT(" | ") + Sv->Company + TEXT(" | ") + WbFmt::Money(Sv->Money) + (Sv->Thumb.IsValid() ? TEXT(" | picture") : TEXT(" | no picture")) : FString(TEXT("none"));
		bOk = Sv && Sv->Name == V2.Replace(TEXT("_"), TEXT(" ")) && (A.Num() < 5 || A[4] != TEXT("thumb") || Sv->Thumb.IsValid());
	}
	else if (What == TEXT("stopped")) { int32 N = 0; for (const FWbVmVehicle& V : Ui->Model.Vehicles) { N += V.bStopped ? 1 : 0; } Found = FString::FromInt(N); bOk = Found == V1; }      // expect stopped N: trains standing in the depot they were sent to
	else if (What == TEXT("year")) { Found = FString::FromInt(Ui->Model.Clock.Year); bOk = V1.StartsWith(TEXT(">")) ? Ui->Model.Clock.Year >= FCString::Atoi(*V1.Mid(1)) : Found == V1; }
	else if (What == TEXT("era")) { Found = Ui->Model.Clock.EraName.IsEmpty() ? FString(TEXT("none")) : Ui->Model.Clock.EraName; bOk = Found == V1.Replace(TEXT("_"), TEXT(" ")); }
	else if (What == TEXT("replace")) { const FWbVmVehicle* V = Ui->Model.Vehicles.Num() > 0 ? &Ui->Model.Vehicles[0] : nullptr; Found = V ? (V->ReplaceWith.IsEmpty() ? FString(TEXT("none")) : V->ReplaceWith) : FString(TEXT("no train")); bOk = V1 == TEXT("any") ? (V && !V->ReplaceWith.IsEmpty()) : Found == V1.Replace(TEXT("_"), TEXT(" ")); }
	else if (What == TEXT("age")) { const FWbVmVehicle* V = Ui->Model.Vehicles.Num() > 0 ? &Ui->Model.Vehicles[0] : nullptr; Found = V ? FString::Printf(TEXT("%d of %d"), V->AgeYears, V->LifeYears) : FString(TEXT("no train")); bOk = V && V->AgeYears >= FCString::Atoi(*V1); }
	else if (What == TEXT("pick")) { Found = Ui->Saves.IsValidIndex(Ui->SavePick) ? Ui->Saves[Ui->SavePick].Name : FString(TEXT("none")); bOk = Found == V1.Replace(TEXT("_"), TEXT(" ")); }      // expect pick <save name>: the row chosen on the saved games screen
	else if (What == TEXT("company")) { Found = Ui->Model.Company.Name; bOk = Found == V1.Replace(TEXT("_"), TEXT(" ")); }
	else if (What == TEXT("county")) { Found = Ui->NgCountyName.IsEmpty() ? FString(TEXT("none")) : Ui->NgCountyName; bOk = V1 == TEXT("any") ? !Ui->NgCountyName.IsEmpty() : Found == V1; }
	else if (What == TEXT("accounts")) { Found = OnOff(Ui->Model.Company.bMoneyKnown); bOk = Found == V1; }
	else if (What == TEXT("running"))
	{
		// expect running N: that many trains are out on the line (not in a depot)
		int32 N = 0;
		for (const FWbVmVehicle& V : Ui->Model.Vehicles) { N += V.bInDepot ? 0 : 1; }
		Found = FString::FromInt(N); bOk = Found == V1;
	}
	else { Found = TEXT("unknown check"); }
	FString Rest;
	for (int32 i = 1; i < A.Num(); ++i) { Rest += (i > 1 ? TEXT(" ") : TEXT("")) + A[i]; }
	ExpectLog.Add(FString::Printf(TEXT("%s  line %d: %s  (found: %s)"), bOk ? TEXT("PASS") : TEXT("FAIL"), ScriptLine, *Rest, *Found));
	ExpectFailed += bOk ? 0 : 1;
	if (!bOk) { UE_LOG(LogWb, Warning, TEXT("LogWb: ui script: %s"), *ExpectLog.Last()); }
	return bOk;
}

void UWbUiSubsystem::UpdateDemandLook(float DeltaTime)
{
	// The demand overlay is a map mode: the world behind the arcs recedes, half its colour and darker, so the flows
	// read over any landscape. An unbound post-process volume of the interface's own, eased in and out (0.25 s).
	const float Want = Ui && Ui->bDemand && !Ui->MenuUp() ? 1.0f : 0.0f;
	// On a map past 8 km the camera does not fly up over the whole map (streaming a 32 km region from 50 km up froze the
	// game); the map shows its biggest flows over the view the player has, and the player zooms out as far as they like.
	if (Want > 0.0f && !bDemandCamSet && WS && FMath::Max(WS->MapSizeM.X, WS->MapSizeM.Y) > 8000.0f && GEngine)
	{
		bDemandCamSet = true;
		GEngine->Exec(GetWorld(), TEXT("wb.Set cam.map_view 0"));
	}
	DemandLookW = FMath::FInterpConstantTo(DemandLookW, Want, DeltaTime, 4.0f);
	if (DemandLookW <= 0.0f && !DemandLook) { return; }
	UWorld* World = GetWorld();
	if (!World) { return; }
	if (!DemandLook)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		DemandLook = World->SpawnActor<APostProcessVolume>(Params);
		if (!DemandLook) { return; }
		DemandLook->bUnbound = true;
		DemandLook->Priority = 1000.0f;
		FPostProcessSettings& Pp = DemandLook->Settings;
		Pp.bOverride_ColorSaturation = true; Pp.ColorSaturation = FVector4(0.45, 0.45, 0.45, 1.0);
		Pp.bOverride_ColorGain = true; Pp.ColorGain = FVector4(0.62, 0.64, 0.68, 1.0);
	}
	DemandLook->BlendWeight = DemandLookW;
	DemandLook->bEnabled = DemandLookW > 0.0f;
}
