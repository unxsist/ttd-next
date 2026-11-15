#include "WbGraphics.h"
#include "WbCommon.h"
#include "WbTune.h"

#include "HAL/IConsoleManager.h"
#include "RHI.h"
#include "RHIStats.h"
#include "DynamicRHI.h"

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
	const bool bRt = Gi >= 2;
	Set(TEXT("r.Lumen.HardwareRayTracing"), bRt ? 1.0f : 0.0f, bRt);
	Set(TEXT("r.RayTracing.Enable"), bRt ? 1.0f : 0.0f, bRt);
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
