// The railway's simulation thread: runs the fixed tick the game thread asks for.
//
// Same idea as FWbSimThread (WaybillCore), which cannot be used yet: its Stop() hides
// FRunnable::Stop(), the engine calls that while the thread object is being deleted, and Stop()
// then deletes the thread again until the stack runs out (seen at every exit; reported).
// When that is fixed this class can go and AWbRailWorld can use FWbSimThread.
#pragma once

#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include "Templates/Function.h"

#include <atomic>

class WAYBILL_API FWbRailTicker : public FRunnable
{
public:
	virtual ~FWbRailTicker() override { Shutdown(); }

	/** TickFn runs on the simulation thread, once per tick, in order. */
	void Begin(double InTicksPerSecond, TFunction<void()> InTickFn);
	void Shutdown();
	/** Game thread, each frame: run every tick that is due at SimSeconds. With bWait it returns when they have run. */
	void AdvanceTo(double SimSeconds, bool bWait);

	double GetAverageTickMs() const { return AvgMs.load(std::memory_order_relaxed); }
	double GetWorstTickMs() const { return WorstMs.load(std::memory_order_relaxed); }

	virtual uint32 Run() override;
	virtual void Stop() override { bQuit = true; }   // the engine's request to end the loop; never deletes anything

private:
	TFunction<void()> TickFn;
	class FRunnableThread* Thread = nullptr;
	class FEvent* Wake = nullptr;
	class FEvent* Done = nullptr;
	double TicksPerSecond = 30.0;
	std::atomic<uint64> Target { 0 };
	std::atomic<uint64> Completed { 0 };
	std::atomic<bool> bQuit { false };
	std::atomic<double> AvgMs { 0.0 };
	std::atomic<double> WorstMs { 0.0 };
};
