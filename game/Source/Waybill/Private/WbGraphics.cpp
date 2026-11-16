#include "WbGraphics.h"
#include "WbCommon.h"
#include "WbTune.h"

#include "HAL/IConsoleManager.h"
#include "RHI.h"
#include "RHIStats.h"
#include "DynamicRHI.h"
#include "DynamicResolutionState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericWindow.h"
#include "Misc/App.h"
#include "RenderTimer.h"
#include "Widgets/SWindow.h"
#include "Containers/Ticker.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <windows.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
	/** Sets a console variable, remembering its value as the game was made the first time (bMade puts that back). */
	void Set(const TCHAR* Name, float Value, bool bMade)
	{
		static TMap<FString, FString> Made;
		IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
		if (!V) { return; }
		if (!Made.Contains(Name)) { Made.Add(Name, V->GetString()); }
		if (bMade) { V->Set(*Made[Name], ECVF_SetByCode); }
		else { V->Set(Value, ECVF_SetByCode); }
	}
	void Tune(const TCHAR* Key, float Value) { FWbTune::Get().Set(Key, FString::SanitizeFloat(Value)); }
}

int64 WbGraphics::VideoMemoryMB()
{
	FTextureMemoryStats Stats;
	RHIGetTextureMemoryStats(Stats);
	return Stats.DedicatedVideoMemory > 0 ? Stats.DedicatedVideoMemory / (1024 * 1024) : 0;
}

int32 WbGraphics::Recommended()
{
	const int64 Mb = VideoMemoryMB();
	if (Mb <= 0) { return 2; }
	return Mb >= 14000 ? 3 : Mb >= 10000 ? 2 : Mb >= 6000 ? 1 : 0;
}

void WbGraphics::Apply(int32 Gi, int32 Textures, int32 ViewDist)
{
	Gi = FMath::Clamp(Gi, 0, 3);
	Textures = FMath::Clamp(Textures, 0, 3);
	ViewDist = FMath::Clamp(ViewDist, 0, 3);
	// Light: ray tracing only at High and Ultra. Off, its acceleration structures are freed (r.RayTracing.EnableOnDemand).
	// Since 15 November no level traces the card's ray tracing by default (perf-gpu: the same light from the game camera
	// for 6 to 8 ms less at 3440 x 1440); tune graphics.hwrt 1 gives it back to High and Ultra.
	const bool bRt = Gi >= 2 && FWbTune::Get().F(TEXT("graphics.hwrt"), 0.0f) > 0.5f;
	Set(TEXT("r.Lumen.HardwareRayTracing"), bRt ? 1.0f : 0.0f, false);
	Set(TEXT("r.RayTracing.Enable"), bRt ? 1.0f : 0.0f, false);
	// Textures: the streaming pools, MB. Ultra is the game as it was made (r.Streaming.PoolSize 4000).
	static const float Pool[3] = { 700.0f, 1200.0f, 2200.0f }, Nanite[3] = { 192.0f, 256.0f, 384.0f };
	Set(TEXT("r.Streaming.PoolSize"), Textures < 3 ? Pool[Textures] : 0.0f, Textures == 3);
	Set(TEXT("r.Nanite.Streaming.StreamingPoolSize"), Textures < 3 ? Nanite[Textures] : 0.0f, Textures == 3);
	// Low renders at three quarters of the screen and lets the upscaler make it whole: the renderer's own buffers
	// (Lumen, shadows, the upscaler's history) shrink with it, and the frame costs about two thirds.
	Set(TEXT("r.ScreenPercentage"), 75.0f, Gi > 0);
	// View distance: the land's cells (pixels a cell may cover through the lens) and the ground's fine detail (metres round the camera).
	static const float CellPx[4] = { 28.0f, 20.0f, 14.0f, 12.0f }, Window[4] = { 1024.0f, 1536.0f, 2048.0f, 2048.0f };
	Tune(TEXT("terrain.cell_px"), CellPx[ViewDist]);
	Tune(TEXT("terrain.cell_px_off"), CellPx[ViewDist] * 4.0f);
	Tune(TEXT("ground.window_m"), Window[ViewDist]);
	UE_LOG(LogWb, Display, TEXT("LogWb: graphics: light %d (ray tracing %s), textures %d, view distance %d; card %lld MB"), Gi, bRt ? TEXT("on") : TEXT("off"), Textures, ViewDist, VideoMemoryMB());
}

// ------------------------------------------------------------------------------------------------ the governor (perf-gpu)

namespace
{
	bool GGovernorOn = false, GGovernorSet = false;
	// Anticipation: a cut or a fast zoom costs the card a burst of work (shadow pages, Lumen's cards, streaming) on the very
	// frame it happens, before the dynamic resolution has seen a single slow frame. So when the camera jumps, the
	// resolution is capped for a few frames; the upscaler's history restarts on a cut anyway, so it is not seen.
	FTSTicker::FDelegateHandle GTicker;
	FVector GLastCam = FVector::ZeroVector;
	bool bHaveCam = false;
	int32 GCapFrames = 0;
	float GCapPct = 70.0f, GJump = 0.08f;
	int32 GCapLength = 10;
	float GTargetMs = 1000.0f / 60.0f;
	FWbGovernorNow GNow;

	void Cv(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) { V->Set(Value, ECVF_SetByCode); }
		else { UE_LOG(LogWb, Warning, TEXT("LogWb: governor: no console variable %s"), Name); }
	}
}

float WbGraphics::DisplayHz()
{
	float Hz = 0.0f;
#if PLATFORM_WINDOWS
	HWND Wnd = nullptr;
	if (GEngine && GEngine->GameViewport)
	{
		TSharedPtr<SWindow> W = GEngine->GameViewport->GetWindow();
		if (W.IsValid() && W->GetNativeWindow().IsValid()) { Wnd = (HWND)W->GetNativeWindow()->GetOSWindowHandle(); }
	}
	HMONITOR Mon = Wnd ? MonitorFromWindow(Wnd, MONITOR_DEFAULTTOPRIMARY) : MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
	MONITORINFOEXW Info;
	Info.cbSize = sizeof(Info);
	if (Mon && GetMonitorInfoW(Mon, &Info))
	{
		DEVMODEW Mode;
		FMemory::Memzero(Mode);
		Mode.dmSize = sizeof(Mode);
		if (EnumDisplaySettingsW(Info.szDevice, ENUM_CURRENT_SETTINGS, &Mode) && Mode.dmDisplayFrequency > 1) { Hz = float(Mode.dmDisplayFrequency); }
	}
#endif
	return Hz > 1.0f ? Hz : 60.0f;
}

namespace
{
	bool GovernorTick(float)
	{
		if (!GGovernorOn || !GEngine) { return true; }
		const UWorld* World = GEngine->GetCurrentPlayWorld();
		const APlayerController* Pc = World ? World->GetFirstPlayerController() : nullptr;
		const APlayerCameraManager* Cam = Pc ? Pc->PlayerCameraManager.Get() : nullptr;
		if (!Cam) { return true; }
		const FVector P = Cam->GetCameraLocation();
		// a jump: further in one frame than a share of the camera's height (cm; at least 50 m of height counted)
		const double Moved = bHaveCam ? FVector::Dist(P, GLastCam) : 0.0;
		const bool bJump = bHaveCam && Moved > GJump * FMath::Max(FMath::Abs(P.Z), 5000.0);
		GLastCam = P; bHaveCam = true;
		static IConsoleVariable* MaxPct = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicRes.MaxScreenPercentage"));
		if (!MaxPct) { return true; }
		if (bJump)
		{
			if (GCapFrames == 0) { MaxPct->Set(GCapPct, ECVF_SetByCode); }
			GCapFrames = GCapLength;
		}
		else if (GCapFrames > 0 && --GCapFrames == 0)
		{
			MaxPct->Set(100.0f, ECVF_SetByCode);
		}
		return true;
	}
}

void WbGraphics::SetGovernor(bool bOn, float TargetHz, int32 MinScreenPct)
{
	GGovernorSet = true;
	GGovernorOn = bOn;
	const float Hz = TargetHz > 1.0f ? TargetHz : DisplayHz();
	GTargetMs = 1000.0f / Hz;
	// Unreal's dynamic resolution, from the card's own timings only (UseCPUTimeLogic 0): the game thread being slow
	// never lowers the picture. It holds the card about 8 % under the refresh's frame time, and drops at once after
	// two frames over (a cut to a new place, a burst of streaming) so a frame never misses the monitor's floor.
	Cv(TEXT("r.DynamicRes.FrameTimeBudget"), GTargetMs);
	Cv(TEXT("r.DynamicRes.MinScreenPercentage"), float(FMath::Clamp(MinScreenPct, 33, 100)));
	Cv(TEXT("r.DynamicRes.MaxScreenPercentage"), 100.0f);
	Cv(TEXT("r.DynamicRes.TargetedGPUHeadRoomPercentage"), 8.0f);
	Cv(TEXT("r.DynamicRes.MaxConsecutiveOverBudgetGPUFrameCount"), 1.0f);
	Cv(TEXT("r.DynamicRes.UseCPUTimeLogic"), 0.0f);
	Cv(TEXT("r.DynamicRes.OperationMode"), 1.0f);   // on as the user setting says
	if (GEngine) { GEngine->SetDynamicResolutionUserSetting(bOn); }
	// FreeSync / variable refresh (perf-gpu, 16 November): vsync costs a steady 15 % on the build PC (53 fps where the frame
	// takes 13 ms) and lets frames fall under the monitor's floor; vsync off with the rate capped one under the
	// refresh holds 59 inside the range, without tearing on a variable-refresh monitor (docs/perf/gpu.md). Applied
	// when the player has set no frame cap of their own (the settings' "match the monitor" does the same).
	if (bOn && GEngine)
	{
		const UGameUserSettings* Gus = GEngine->GetGameUserSettings();
		static IConsoleVariable* MaxFps = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"));
		if (Gus && Gus->GetFrameRateLimit() <= 0.0f && MaxFps && FWbTune::Get().F(TEXT("perf.cap_under_refresh"), 1.0f) > 0.5f)
		{
			MaxFps->Set(FMath::Max(30.0f, Hz - 1.0f), ECVF_SetByCode);
		}
	}
	// the cap after a cut or a fast zoom (tune perf.jump_cap_pct, perf.jump_frames, perf.jump_share; 0 frames turns it off)
	GCapPct = FMath::Clamp(FWbTune::Get().F(TEXT("perf.jump_cap_pct"), 70.0f), float(MinScreenPct), 100.0f);
	GCapLength = int32(FWbTune::Get().F(TEXT("perf.jump_frames"), 10.0f));
	GJump = FWbTune::Get().F(TEXT("perf.jump_share"), 0.08f);
	if (!GTicker.IsValid() && GCapLength > 0) { GTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&GovernorTick)); }
	UE_LOG(LogWb, Display, TEXT("LogWb: governor %s: %.0f Hz (%.2f ms), %d %% to 100 %% of the screen"), bOn ? TEXT("on") : TEXT("off"), Hz, GTargetMs, MinScreenPct);
}

bool WbGraphics::GovernorNow(FWbGovernorNow& Out)
{
	if (!GGovernorOn || !GEngine) { return false; }
	FDynamicResolutionStateInfos Infos;
	GEngine->GetDynamicResolutionCurrentStateInfos(Infos);
	const float Pct = Infos.Status == EDynamicResolutionStatus::Enabled ? Infos.ResolutionFractionApproximations[GDynamicPrimaryResolutionFraction] * 100.0f : 100.0f;
	const float Gpu = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	const float Game = FPlatformTime::ToMilliseconds(GGameThreadTime);
	const float Frame = float(FApp::GetDeltaTime() * 1000.0);
	// smoothed for a line a person reads (about half a second)
	const float A = 0.1f;
	GNow.ScreenPct = FMath::Lerp(GNow.ScreenPct, Pct, A);
	GNow.GpuMs = FMath::Lerp(GNow.GpuMs, Gpu, A);
	GNow.GameMs = FMath::Lerp(GNow.GameMs, Game, A);
	GNow.FrameMs = FMath::Lerp(GNow.FrameMs, Frame, A);
	GNow.TargetMs = GTargetMs;
	GNow.bGpuBound = GNow.GpuMs >= GNow.GameMs - 0.5f;
	Out = GNow;
	return true;
}

void WbGraphics::Preset(int32 Level, FWbGraphicsLevels& Out)
{
	// Every switch at the preset's level (docs/perf/presets.md says what each costs and gives); textures follow the
	// card's memory, never above what the preset asks.
	const int32 L = FMath::Clamp(Level, 0, 3);
	Out.Shadows = Out.Gi = Out.Cover = Out.Life = Out.Aa = Out.ViewDist = L;
	Out.Textures = FMath::Min(L, Recommended());
}

float WbGraphics::CostMs(const TCHAR* Switch, int32 Level)
{
	// Measured GPU ms against Ultra at 3440 x 1440 (RX 9070 XT, the busy 2030 region, tools/perf/gate.sh): filled from
	// docs/perf/presets.md as the measurements come in.
	struct FRow { const TCHAR* Name; float Ms[4]; };
	static const FRow Rows[] =
	{
		// measured (docs/perf/gpu.md, A/B 2 and 3): the sun's shadows at Epic density, Lumen at High instead of Epic
		{ TEXT("Shadows"), { 0.0f, 0.0f, -0.3f, 0.0f } },
		{ TEXT("Gi"), { 0.0f, 0.0f, -1.5f, 0.0f } },
		{ TEXT("Cover"), { 0.0f, 0.0f, 0.0f, 0.0f } },
		{ TEXT("Life"), { 0.0f, 0.0f, 0.0f, 0.0f } },
		{ TEXT("Aa"), { 0.0f, 0.0f, 0.0f, 0.0f } },
		{ TEXT("ViewDist"), { 0.0f, 0.0f, 0.0f, 0.0f } },
		{ TEXT("Textures"), { 0.0f, 0.0f, 0.0f, 0.0f } },
	};
	for (const FRow& R : Rows) { if (FCString::Stricmp(R.Name, Switch) == 0) { return R.Ms[FMath::Clamp(Level, 0, 3)]; } }
	return 0.0f;
}

bool WbGraphics::GovernorWasSet() { return GGovernorSet; }
