#include "WbLoading.h"

#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Ui/WbUiCore.h"

#include <atomic>

namespace
{
	FCriticalSection GWbLoadingLock;
	FWbLoading::FView GWbLoadingView;
	std::atomic<bool> GWbLoadingActive{ false };
	double GWbLoadingPumpedAt = 0.0;
}

void FWbLoading::Begin(const FString& What, const FString& Caption, const FString& Picture)
{
	FScopeLock Lock(&GWbLoadingLock);
	const uint32 Serial = GWbLoadingView.Serial + 1;
	GWbLoadingView = FView();
	GWbLoadingView.bActive = true;
	GWbLoadingView.What = What;
	GWbLoadingView.Caption = Caption;
	GWbLoadingView.Picture = Picture;
	GWbLoadingView.Since = GWbLoadingView.StepAt = FPlatformTime::Seconds();
	GWbLoadingView.Serial = Serial;
	GWbLoadingActive = true;
}

void FWbLoading::Step(const TCHAR* Stage, float Fraction)
{
	FScopeLock Lock(&GWbLoadingLock);
	if (!GWbLoadingView.bActive) { return; }
	if (Stage && *Stage) { GWbLoadingView.Stage = Stage; }
	GWbLoadingView.Fraction = FMath::Max(GWbLoadingView.Fraction, FMath::Clamp(Fraction, 0.0f, 1.0f));
	GWbLoadingView.StepAt = FPlatformTime::Seconds();
	GWbLoadingView.bStepped = true;
}

void FWbLoading::Pump()
{
	if (!IsInGameThread() || !GWbLoadingActive) { return; }
	const double Now = FPlatformTime::Seconds();
	if (Now - GWbLoadingPumpedAt < 0.1) { return; }
	GWbLoadingPumpedAt = Now;
	// Windows marks a window "not responding" when its thread has not taken its messages for about 5 s. The movie
	// player's own pump runs only after the level has loaded (WaitForMovieToFinish), so a blocking build asks here.
	// Slate defers what it is given (input) to its next tick; nothing is handled re-entrantly.
	FPlatformApplicationMisc::PumpMessages(true);
}

void FWbLoading::End()
{
	FScopeLock Lock(&GWbLoadingLock);
	GWbLoadingView.bActive = false;
	GWbLoadingView.Fraction = 1.0f;
	GWbLoadingActive = false;
}

bool FWbLoading::IsActive() { return GWbLoadingActive; }

FWbLoading::FView FWbLoading::Read()
{
	FScopeLock Lock(&GWbLoadingLock);
	return GWbLoadingView;
}

FString FWbLoading::EraPicture(int32 Year)
{
	static const int32 Eras[] = { 1850, 1905, 1920, 1955, 1995, 2030 };
	int32 Era = Eras[0];
	for (int32 E : Eras) { if (Year >= E) { Era = E; } }
	const FString Path = FWbUiTheme::Dir() / TEXT("Loading") / FString::Printf(TEXT("loading_%d.jpg"), Era);
	return FPaths::FileExists(Path) ? Path : FString();
}
