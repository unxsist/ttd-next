// The world's side of the loading curtain (perf-cpu, with the interface's FWbLoading): the stages of a load as they
// happen, the window kept answering Windows inside long stretches of the game thread, and work that can run on a
// worker run there while the game thread keeps pumping. Compiles to nothing until the interface's WbLoading.h is in.
#pragma once

#include "CoreMinimal.h"
#include "Async/Async.h"
#include "HAL/PlatformProcess.h"

#if __has_include("WbLoading.h")
#include "WbLoading.h"
#define WB_HAVE_LOADING 1
#else
#define WB_HAVE_LOADING 0
#endif

namespace WbLoad
{
	/** The stage under way and the share of the whole load done (0..1). Any thread. */
	inline void Step(const TCHAR* Stage, float Fraction)
	{
#if WB_HAVE_LOADING
		FWbLoading::Step(Stage, Fraction);
#endif
	}
	/** In a long loop on the game thread: keeps the window answering (at most every 100 ms; cheap to call often). */
	inline void Pump()
	{
#if WB_HAVE_LOADING
		FWbLoading::Pump();
#endif
	}
	inline bool Active()
	{
#if WB_HAVE_LOADING
		return FWbLoading::IsActive();
#else
		return false;
#endif
	}
	inline void End()
	{
#if WB_HAVE_LOADING
		FWbLoading::End();
#endif
	}
	/** Runs Work on a worker thread and pumps the window here until it is done. Work must not touch UObjects. */
	template <typename TFn>
	void OffThread(TFn&& Work)
	{
		TFuture<void> Done = Async(EAsyncExecution::ThreadPool, Forward<TFn>(Work));
		while (!Done.IsReady())
		{
			Pump();
			FPlatformProcess::Sleep(0.005f);
		}
		Done.Wait();
	}
}
