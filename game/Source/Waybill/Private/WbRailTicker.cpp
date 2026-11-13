#include "WbRailTicker.h"

#include "HAL/Event.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/RunnableThread.h"

void FWbRailTicker::Begin(double InTicksPerSecond, TFunction<void()> InTickFn)
{
	Shutdown();
	TicksPerSecond = FMath::Max(InTicksPerSecond, 1.0);
	TickFn = MoveTemp(InTickFn);
	Target = 0;
	Completed = 0;
	bQuit = false;
	AvgMs = 0.0;
	WorstMs = 0.0;
	Wake = FPlatformProcess::GetSynchEventFromPool(false);
	Done = FPlatformProcess::GetSynchEventFromPool(false);
	Thread = FRunnableThread::Create(this, TEXT("WbRailSimulation"), 0, TPri_AboveNormal);
}

void FWbRailTicker::Shutdown()
{
	FRunnableThread* Old = Thread;
	if (!Old) { return; }
	Thread = nullptr;   // first: deleting the thread calls Stop(), which must find nothing left to do
	bQuit = true;
	Wake->Trigger();
	Old->WaitForCompletion();
	delete Old;
	FPlatformProcess::ReturnSynchEventToPool(Wake);
	FPlatformProcess::ReturnSynchEventToPool(Done);
	Wake = Done = nullptr;
}

void FWbRailTicker::AdvanceTo(double SimSeconds, bool bWait)
{
	if (!Thread) { return; }
	const uint64 Due = uint64(FMath::Max(FMath::FloorToDouble(SimSeconds * TicksPerSecond), 0.0));
	if (Due > Target.load(std::memory_order_relaxed))
	{
		Target.store(Due, std::memory_order_release);
		Wake->Trigger();
	}
	if (bWait)
	{
		while (Completed.load(std::memory_order_acquire) < Due && !bQuit) { Done->Wait(2); }
	}
}

uint32 FWbRailTicker::Run()
{
	while (!bQuit)
	{
		if (Completed.load(std::memory_order_relaxed) >= Target.load(std::memory_order_acquire))
		{
			Wake->Wait(8);
			continue;
		}
		const double T0 = FPlatformTime::Seconds();
		TickFn();
		const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		const double Avg = AvgMs.load(std::memory_order_relaxed);
		AvgMs.store(Avg <= 0.0 ? Ms : Avg + (Ms - Avg) * 0.05, std::memory_order_relaxed);
		if (Ms > WorstMs.load(std::memory_order_relaxed)) { WorstMs.store(Ms, std::memory_order_relaxed); }
		Completed.fetch_add(1, std::memory_order_release);
		Done->Trigger();
	}
	return 0;
}
