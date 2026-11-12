#include "WbSimThread.h"

#include "HAL/Event.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/RunnableThread.h"

FWbSimThread::~FWbSimThread()
{
	Shutdown();
}

void FWbSimThread::Start(double InTicksPerSecond, TFunction<void(uint64)> InTickFn)
{
	Shutdown();
	TicksPerSecond = FMath::Max(InTicksPerSecond, 1.0);
	TickFn = MoveTemp(InTickFn);
	Target = 0;
	Completed = 0;
	bStop = false;
	AvgTickMs = 0.0;
	WorstTickMs = 0.0;
	Wake = FPlatformProcess::GetSynchEventFromPool(false);
	Done = FPlatformProcess::GetSynchEventFromPool(false);
	Thread = FRunnableThread::Create(this, TEXT("WbSimulation"), 0, TPri_AboveNormal);
}

void FWbSimThread::Shutdown()
{
	if (!Thread)
	{
		return;
	}
	bStop = true;
	Wake->Trigger();
	Thread->WaitForCompletion();
	FRunnableThread* Old = Thread;
	Thread = nullptr;
	delete Old;
	FPlatformProcess::ReturnSynchEventToPool(Wake);
	FPlatformProcess::ReturnSynchEventToPool(Done);
	Wake = Done = nullptr;
}

void FWbSimThread::AdvanceTo(double SimSeconds, bool bWait)
{
	if (!Thread)
	{
		return;
	}
	const uint64 Due = uint64(FMath::Max(FMath::FloorToDouble(SimSeconds * TicksPerSecond), 0.0));
	if (Due > Target.load(std::memory_order_relaxed))
	{
		Target.store(Due, std::memory_order_release);
		Wake->Trigger();
	}
	if (bWait)
	{
		while (Completed.load(std::memory_order_acquire) < Due && !bStop)
		{
			Done->Wait(2);
		}
	}
}

uint32 FWbSimThread::Run()
{
	while (!bStop)
	{
		const uint64 Next = Completed.load(std::memory_order_relaxed) + 1;
		if (Next > Target.load(std::memory_order_acquire))
		{
			Wake->Wait(8);
			continue;
		}
		const double T0 = FPlatformTime::Seconds();
		TickFn(Next);
		const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		const double Avg = AvgTickMs.load(std::memory_order_relaxed);
		AvgTickMs.store(Avg <= 0.0 ? Ms : Avg + (Ms - Avg) * 0.05, std::memory_order_relaxed);
		if (Ms > WorstTickMs.load(std::memory_order_relaxed)) { WorstTickMs.store(Ms, std::memory_order_relaxed); }
		Completed.store(Next, std::memory_order_release);
		Done->Trigger();
	}
	return 0;
}
