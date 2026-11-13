#include "Ui/WbUiSubsystem.h"
#include "Ui/WbUi.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGameMode.h"
#include "WbRailWorld.h"
#include "WbSimBridge.h"
#include "WbTrains.h"
#include "WbUiSimHost.h"

#include "Components/SceneCaptureComponent2D.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "UnrealClient.h"
#include "Widgets/SLeafWidget.h"

#include <string>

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

	virtual bool HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& E) override
	{
		FWbUi* Ui = Owner.IsValid() ? Owner->GetUi() : nullptr;
		FVector2f P;
		if (!Ui || !Pos(E, P)) { return false; }
		// While a drag that began on the world is going on, the interface does not see the pointer.
		Ui->In.Mouse = (bWorld[0] || bWorld[1] || bWorld[2]) ? FVector2f(-1000.0f, -1000.0f) : P / FMath::Max(Ui->Scale, 0.01f);
		Ui->In.bAlt = E.IsAltDown(); Ui->In.bCtrl = E.IsControlDown(); Ui->In.bShift = E.IsShiftDown();
		return false;
	}

	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& E) override
	{
		FWbUi* Ui = Owner.IsValid() ? Owner->GetUi() : nullptr;
		const int32 B = Button(E.GetEffectingButton());
		FVector2f P;
		if (!Ui || B < 0 || !Pos(E, P)) { return false; }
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
		bWorld[B] = false;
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
		FVector2f P;
		if (!Ui || !Pos(E, P) || !Ui->WantsMouse(P)) { return false; }
		Ui->In.Wheel += E.GetWheelDelta();     // over a pane the wheel scrolls the pane, never the world
		return true;
	}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& E) override
	{
		FWbUi* Ui = Owner.IsValid() ? Owner->GetUi() : nullptr;
		if (!Ui) { return false; }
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
	TSet<FKey> Consumed;
};

// ------------------------------------------------------------------------------------------------ subsystem

UWbUiSubsystem::UWbUiSubsystem() = default;
UWbUiSubsystem::~UWbUiSubsystem() = default;

void UWbUiSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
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
	Ui->Project = [this](const FVector& World, FVector2f& Out)
	{
		APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		FVector2D Screen;
		if (!PC || !Ui || !PC->ProjectWorldLocationToScreen(World, Screen, false)) { return false; }
		Out = FVector2f(float(Screen.X), float(Screen.Y)) / FMath::Max(Ui->Scale, 0.01f);
		return true;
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
		const int32 Index = VehicleId == TEXT("g7") ? 1 : 0;
		if (!bOn) { Cam->SetFollow(TFunction<bool(FVector&)>()); return; }
		TWeakObjectPtr<UWbUiSubsystem> Self(this);
		Cam->SetFollow([Self, Index](FVector& OutMapPos)
		{
			if (!Self.IsValid()) { return false; }
			// The train the player sees is the railway's; the bridge's is the fallback.
			FWbRailVehicleInfo Info;
			if (Self->RailVehicle(Index, 0, Info)) { OutMapPos = Info.Position; return true; }
			AWbTrains* Trains = AWbTrains::Get(Self.Get());
			return Trains && Trains->GetTrainPosition(Index, OutMapPos);
		});
	};
	Root = SNew(SWbUiRoot, this);
	GEngine->GameViewport->AddViewportWidgetContent(Root.ToSharedRef(), 100);
	Input = MakeShared<FWbUiInputProcessor>(this);
	FSlateApplication::Get().RegisterInputPreProcessor(Input);
	ShotHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &UWbUiSubsystem::OnScreenshot);
	StartSimulation();
	InstallCursors();

	if (bScript)
	{
		FString Text;
		if (FFileHelper::LoadFileToString(Text, *ScriptFile)) { Text.ParseIntoArrayLines(Script, true); }
		else { UE_LOG(LogWb, Error, TEXT("LogWb: cannot read the interface script %s"), *ScriptFile); }
		IFileManager::Get().MakeDirectory(*(Wb::OutDir() / TEXT("ui")), true);
		ScriptWait = 20;
		Ui->bCapture = true;
		bSimOverlay = false;          // a script asks for the simulation with "sim on"
	}
	else
	{
		// The default layout: the lines manager, the hero train and a pinned live view of the goods train.
		Ui->Open(TEXT("lines"));
		Ui->Open(TEXT("vehicle"), TEXT("e3"));
		Ui->Open(TEXT("liveview"), TEXT("g7"), -1, true);
		Ui->ShowNews();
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
	delete Ui;
	Ui = nullptr;
	delete Sim;
	Sim = nullptr;
	Super::Deinitialize();
}

void UWbUiSubsystem::Paint(FSlateWindowElementList& Out, int32& Layer, const FGeometry& Geometry)
{
	if (!Ui) { return; }
	const FVector2f Size = FVector2f(Geometry.GetLocalSize()) * Geometry.Scale;
	if (Size.X < 320.0f || Size.Y < 200.0f) { return; }     // the first frames, before the viewport has its size
	Ui->Frame(Size.X, Size.Y, float(FApp::GetDeltaTime()));
	Ui->D.Flush(Out, Layer, FVector2f(Geometry.GetAbsolutePosition()));
	Ui->Glyphs.Upload();
}

void UWbUiSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!Ui) { return; }
	++Frame;
	StepSimulation(DeltaTime);
	if (bSimOverlay) { ApplySnapshot(); }
	UpdateLiveViews();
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
			PerfRows.Add(FString::Printf(TEXT("{\"name\":\"%s\",\"frames\":%d,\"frame_ms\":%.3f,\"frame_p99_ms\":%.3f,\"fps\":%.1f,\"game_ms\":%.3f,\"render_ms\":%.3f,\"gpu_ms\":%.3f,\"gpu_p99_ms\":%.3f,\"live_views\":%d,\"live_every\":%d,\"live_mode\":%d,\"live_res\":%.2f}"),
				*PerfName, PerfFrame.Num(), Fa, Fp, Fa > 0.0f ? 1000.0f / Fa : 0.0f, Ga, Ra, Ua, Up, Lives.Num(), LiveEvery, LiveMode, LiveResolution));
			UE_LOG(LogWb, Display, TEXT("LogWb: ui perf %s"), *PerfRows.Last());
			PerfName.Reset();
			PerfFrame.Reset(); PerfGame.Reset(); PerfRender.Reset(); PerfGpu.Reset();
		}
	}
	if (bScript) { RunScript(); }
}

// ------------------------------------------------------------------------------------------------ the railway's trains

bool UWbUiSubsystem::RailVehicle(int32 Slot, int32 VehicleIndex, FWbRailVehicleInfo& Out) const
{
	// Slot 0 is the express (the railway's "hero" train), slot 1 the next train there is.
	const AWbRailWorld* Rail = AWbRailWorld::Get(this);
	if (!Rail) { return false; }
	const uint32 Hero = Rail->GetHeroTrain();
	if (Slot == 0) { return Hero != 0xFFFFFFFFu && Rail->GetVehicle(Hero, VehicleIndex, Out) && Out.bValid; }
	int32 Seen = 0;
	for (uint32 Id = 0; Id < 16; ++Id)
	{
		if (Id == Hero || !Rail->GetVehicle(Id, VehicleIndex, Out) || !Out.bValid) { continue; }
		if (++Seen == Slot) { return true; }
	}
	Out = FWbRailVehicleInfo();
	return false;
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
	FString Objects, Vehicles, Map;
	const FString Dir = Wb::DataDir() / TEXT("content");
	if (!FFileHelper::LoadFileToString(Objects, *(Dir / TEXT("objects.wbreg"))) || !FFileHelper::LoadFileToString(Vehicles, *(Dir / TEXT("vehicles.wbveh"))) ||
		!FFileHelper::LoadFileToString(Map, *(Dir / TEXT("maps") / TEXT("hollowbrook.wbmap"))))
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: interface: no simulation content under %s; showing stand-in data only"), *Dir);
		return;
	}
	Sim = new FWbUiSimHost();
	std::string Err;
	if (!Sim->Start(std::string(TCHAR_TO_UTF8(*Objects)), std::string(TCHAR_TO_UTF8(*Vehicles)), std::string(TCHAR_TO_UTF8(*Map)), Err))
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

void UWbUiSubsystem::ApplySnapshot()
{
	if (!Sim || !Ui) { return; }
	const std::shared_ptr<const wb::Snapshot> S = Sim->Snapshot();
	if (!S) { return; }
	FWbUiModel& M = Ui->Model;
	if (!M.bFromSimulation)
	{
		M.bFromSimulation = true;
		M.StandIns.Reset();
		M.StandIns.Add(TEXT("company: this year's change"));
		M.StandIns.Add(TEXT("goal, notifications, news"));
		M.StandIns.Add(TEXT("lines: all rows of the lines table (load, profit, 12 months, issues)"));
		M.StandIns.Add(TEXT("vehicle: name, eta, load, income, costs, profit, reliability, age, cargo on board, history, log, route position"));
		M.StandIns.Add(TEXT("station ratings and causes, every Why? sentence, catalogue, finances, mini-map picture, world labels for towns and industries"));
	}
	// ---- from the simulation: the calendar, the company, the trains ----
	static const TCHAR* Seasons[4] = { TEXT("spring"), TEXT("summer"), TEXT("autumn"), TEXT("winter") };
	static const TCHAR* SeasonNames[4] = { TEXT("Spring"), TEXT("Summer"), TEXT("Autumn"), TEXT("Winter") };
	M.Clock.Day = S->day; M.Clock.Month = S->month; M.Clock.Year = S->year;
	M.Clock.YearFrac = float(S->year_q16 / 65536.0);
	const int32 SeasonIndex = int32((S->season_q16 >> 14) & 3);
	M.Clock.Season = Seasons[SeasonIndex];
	const int32 DaysLeft = FMath::Max(1, FMath::RoundToInt((1.0 - double(S->season_q16 & 0x3FFF) / 16384.0) * 365.0 / 4.0));
	M.Clock.NextSeason = FString::Printf(TEXT("%s begins in %d days."), SeasonNames[(SeasonIndex + 1) & 3], DaysLeft);
	M.Clock.Speed = SimSpeed;
	for (int32 i = 0; i < wb::kMaxCompanies; ++i)
	{
		const wb::CompanyView& C = S->companies[i];
		if (C.active)
		{
			if (!C.name.empty()) { M.Company.Name = UTF8_TO_TCHAR(C.name.c_str()); }
			if (!C.unlimited) { M.Company.Balance = C.money; }
			break;
		}
	}
	static const TCHAR* Slots[2] = { TEXT("e3"), TEXT("g7") };
	for (int32 i = 0; i < 2 && i < int32(S->trains.size()); ++i)
	{
		const wb::present::TrainView& T = S->trains[i];
		FWbVmVehicle* V = M.Vehicle(Slots[i]);
		if (!V) { continue; }
		V->SimTrain = T.id;
		V->Speed = FMath::RoundToInt(double(T.speed_q) / 65536.0 * 30.0 / 1000.0 * 3.6);
		FString Station;
		if (S->map)
		{
			for (const wb::StationView& St : S->map->stations) { if (St.id == T.station) { Station = UTF8_TO_TCHAR(St.name.c_str()); } }
		}
		switch (wb::TrainState(T.state))
		{
		case wb::TrainState::Running: case wb::TrainState::Braking: case wb::TrainState::Starting:
			V->State = TEXT("running"); V->StateText = Station.IsEmpty() ? FString(TEXT("Running")) : TEXT("Running from ") + Station; break;
		case wb::TrainState::Dwelling:
			V->State = TEXT("loading"); V->StateText = Station.IsEmpty() ? FString(TEXT("Standing at a platform")) : TEXT("Standing at ") + Station; break;
		case wb::TrainState::Blocked:
			V->State = TEXT("waiting"); V->StateText = TEXT("Waiting for the track ahead"); break;
		case wb::TrainState::NoRoute:
			V->State = TEXT("lost"); V->StateText = TEXT("Cannot find a way to its next stop"); break;
		default:
			V->State = TEXT("waiting"); V->StateText = TEXT("Standing without a line"); break;
		}
		if (S->map && S->map->content)
		{
			const wb::Content& Content = *S->map->content;
			TArray<FWbVmConsist> Consist;
			for (int32 k = 0; k < int32(T.vehicles.size()); ++k)
			{
				const wb::u16 Type = T.vehicles[k];
				if (Type >= Content.vehicles.size()) { continue; }
				const wb::VehicleType& Vt = Content.vehicles[Type];
				FWbVmConsist Car;
				Car.Name = UTF8_TO_TCHAR(Vt.name.c_str());
				Car.Type = Vt.role == wb::VehicleRole::Loco ? TEXT("loco") : Vt.role == wb::VehicleRole::Tender ? TEXT("tender") : TEXT("car");
				Car.Width = Vt.role == wb::VehicleRole::Loco ? 34.0f : 20.0f;
				// STAND-IN: the simulation carries no cargo yet; loads keep the prototype's numbers where a car has one.
				if (V->Consist.IsValidIndex(k) && V->Consist[k].Type == Car.Type) { Car.Load = V->Consist[k].Load; Car.Cap = V->Consist[k].Cap; }
				else if (Car.Type == TEXT("car")) { Car.Cap = 45; }
				if (k == 0)
				{
					V->Model = Car.Name;
					V->MaxSpeed = FMath::RoundToInt(double(Vt.max_speed_mm_s) / 1000.0 * 3.6);
				}
				Consist.Add(Car);
			}
			if (Consist.Num() > 0) { V->Consist = MoveTemp(Consist); }
		}
		// Where it is, how fast and whether it moves: from the train on screen. That is the railway's
		// (AWbRailWorld draws the trains from its own copy of the simulation), else the bridge's, else the
		// stand-in copy's.
		const AWbTrains* Trains = AWbTrains::Get(this);
		bool bPlaced = false;
		FWbRailVehicleInfo RailInfo;
		if (RailVehicle(i, 2, RailInfo))
		{
			V->WorldPos = Wb::ToUE(RailInfo.Position);
			V->WorldDir = FVector(RailInfo.Forward.X, -RailInfo.Forward.Y, RailInfo.Forward.Z).GetSafeNormal();
			V->Speed = FMath::RoundToInt(FMath::Abs(RailInfo.Speed) * 3.6);
			const bool bMoving = FMath::Abs(RailInfo.Speed) > 0.15;
			if (bMoving != (V->State == TEXT("running")))
			{
				V->State = bMoving ? TEXT("running") : TEXT("loading");
				V->StateText = bMoving ? (Station.IsEmpty() ? FString(TEXT("Running")) : TEXT("Running from ") + Station) : (Station.IsEmpty() ? FString(TEXT("Standing at a platform")) : TEXT("Standing at ") + Station);
			}
			bPlaced = true;
		}
		else if (Trains && Trains->GetPoses().IsValidIndex(i) && Trains->GetPoses()[i].Vehicles.Num() > 0)
		{
			const FWbTrainPose& Pose = Trains->GetPoses()[i];
			const FWbVehiclePose& Mid = Pose.Vehicles[FMath::Min(2, Pose.Vehicles.Num() - 1)];
			V->WorldPos = Wb::ToUE(Mid.Body.Pos);
			V->WorldDir = FVector(Mid.Body.Forward.X, -Mid.Body.Forward.Y, Mid.Body.Forward.Z).GetSafeNormal();
			V->Speed = FMath::RoundToInt(FMath::Abs(Pose.SpeedMS) * 3.6);
			const bool bMoving = Pose.State == 2 || Pose.State == 3 || Pose.State == 5;
			if (bMoving != (V->State == TEXT("running")))
			{
				V->State = bMoving ? TEXT("running") : TEXT("loading");
				V->StateText = bMoving ? (Station.IsEmpty() ? FString(TEXT("Running")) : TEXT("Running from ") + Station) : (Station.IsEmpty() ? FString(TEXT("Standing at a platform")) : TEXT("Standing at ") + Station);
			}
			bPlaced = true;
		}
		double Pos[3], Dir[3];
		if (!bPlaced && FWbUiSimHost::TrainPoint(*S, T.id, 14.0, Pos, Dir))
		{
			V->WorldPos = Wb::ToUE(Pos[0], Pos[1], Pos[2]);
			V->WorldDir = FVector(Dir[0], -Dir[1], Dir[2]).GetSafeNormal();
			bPlaced = true;
		}
		if (bPlaced)
		{
			V->bInWorld = true;
			for (FWbVmLabel& L : M.Labels)
			{
				if (L.OpenKind == TEXT("vehicle") && L.OpenKey == V->Id) { L.bInWorld = true; L.WorldPos = V->WorldPos + FVector(0.0, 0.0, 700.0); }
			}
		}
	}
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
		// A pan shot from the lineside: ahead of the engine, looking back along the train.
		FVector Target = FVector(0.0, 0.0, 300.0), Dir = FVector::ForwardVector;
		if (V && V->bInWorld) { Target = V->WorldPos + FVector(0.0, 0.0, 250.0); Dir = V->WorldDir; }
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal();
		// About a hundred metres off: the engine and two coaches fill the view, as on a model railway.
		const FVector Eye = Target + Dir * 2500.0 + Right * (8500.0 + 600.0 * (i % 3)) + FVector(0.0, 0.0, 3800.0);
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
	if (!bShotPending) { return; }
	bShotPending = false;
	TArray<FColor> Opaque(Pixels);
	for (FColor& C : Opaque) { C.A = 255; }
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Opaque.GetData(), Opaque.Num()), Png);
	const FString File = Wb::OutDir() / TEXT("ui") / (PendingShot + TEXT(".png"));
	FFileHelper::SaveArrayToFile(Png, *File);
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
	else if (C == TEXT("sim")) { bSimOverlay = On(); }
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
		Ui->Open(P[0], P.IsValidIndex(1) ? P[1] : FString(), Tab, bPin, bAt ? &At : nullptr);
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
	else if (C == TEXT("shot"))
	{
		PendingShot = Arg;
		bShotPending = true;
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
	else if (C == TEXT("quit")) { FinishScript(); return false; }
	else { UE_LOG(LogWb, Warning, TEXT("LogWb: ui script: unknown command '%s'"), *Line); }
	return true;
}

void UWbUiSubsystem::RunScript()
{
	if (bShotPending || !PerfName.IsEmpty()) { return; }      // the shot or the measurement in progress finishes first
	if (ScriptWait > 0) { --ScriptWait; return; }
	while (ScriptAt < Script.Num())
	{
		const FString Line = Script[ScriptAt++];
		if (!RunCommand(Line)) { return; }
		if (ScriptWait > 0 || bShotPending || !PerfName.IsEmpty()) { return; }
	}
	FinishScript();
}

void UWbUiSubsystem::FinishScript()
{
	if (!bScript) { return; }
	bScript = false;
	FFileHelper::SaveStringToFile(TEXT("[\n") + FString::Join(PerfRows, TEXT(",\n")) + TEXT("\n]\n"), *(Wb::OutDir() / TEXT("ui") / TEXT("perf.json")));
	FFileHelper::SaveStringToFile(FString::Join(Ui->Model.StandIns, TEXT("\n")) + TEXT("\n"), *(Wb::OutDir() / TEXT("ui") / TEXT("standins.txt")));
	UE_LOG(LogWb, Display, TEXT("LogWb: ui script finished"));
	FPlatformMisc::RequestExit(false);
}
