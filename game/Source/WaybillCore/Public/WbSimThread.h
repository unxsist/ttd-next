// The simulation's own thread and the snapshot hand-over to the renderer (spike 5).
#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "HAL/Runnable.h"
#include "Templates/Function.h"

/**
 * Runs a fixed-tick function on its own thread.
 *
 * The game thread owns the clock: every frame it calls AdvanceTo(total simulated seconds) and
 * the thread runs however many ticks are due. That one rule gives
 *   - pause and fast-forward: the game thread scales what it adds per frame;
 *   - captures: with bWait the frame waits for its ticks, so a fixed-step recording is
 *     identical every time however slow the encode is;
 *   - no spiral of death: if the simulation falls behind, the renderer holds the last pose
 *     (the blend factor clamps at 1) instead of the frame rate dropping.
 * The tick function touches only simulation state; it publishes what the renderer needs through
 * a TWbSnapshotPair.
 */
class WAYBILLCORE_API FWbSimThread : public FRunnable
{
public:
	virtual ~FWbSimThread() override;

	/** TickFn runs on the simulation thread, once per tick, in order, starting at tick 1. */
	void Start(double InTicksPerSecond, TFunction<void(uint64 Tick)> InTickFn);
	/** Ends the thread and waits for it. (Not called Stop: that is FRunnable's own hook, which the thread calls while it is being deleted.) */
	void Shutdown();
	bool IsRunning() const { return Thread != nullptr; }

	/** Game thread, each frame. With bWait it returns when every due tick has run. */
	void AdvanceTo(double SimSeconds, bool bWait);

	uint64 GetCompletedTicks() const { return Completed.load(std::memory_order_acquire); }
	double GetTicksPerSecond() const { return TicksPerSecond; }
	double GetAverageTickMs() const { return AvgTickMs.load(std::memory_order_relaxed); }
	double GetWorstTickMs() const { return WorstTickMs.load(std::memory_order_relaxed); }

	virtual uint32 Run() override;
	virtual void Stop() override { bStop = true; }

private:
	TFunction<void(uint64)> TickFn;
	class FRunnableThread* Thread = nullptr;
	class FEvent* Wake = nullptr;
	class FEvent* Done = nullptr;
	double TicksPerSecond = 30.0;
	std::atomic<uint64> Target { 0 };
	std::atomic<uint64> Completed { 0 };
	std::atomic<bool> bStop { false };
	std::atomic<double> AvgTickMs { 0.0 };
	std::atomic<double> WorstTickMs { 0.0 };
};

/**
 * The last two published snapshots of some simulation state, and the blend between them.
 * The renderer shows the world one tick behind the simulation, so that there are always two
 * real states to interpolate between and nothing is ever extrapolated.
 */
template <typename T>
class TWbSnapshotPair
{
public:
	/** Simulation thread, at the end of tick Tick. */
	void Publish(uint64 Tick, T&& State)
	{
		FScopeLock Lock(&Mutex);
		Prev = MoveTemp(Curr);
		PrevTick = CurrTick;
		Curr = MoveTemp(State);
		CurrTick = Tick;
	}

	/**
	 * Game thread. Copies the two snapshots and returns the blend factor for the given clock:
	 * 0 shows OutA (the older), 1 shows OutB. False until two snapshots exist.
	 */
	bool Read(double SimSeconds, double TicksPerSecond, T& OutA, T& OutB, double& OutAlpha) const
	{
		FScopeLock Lock(&Mutex);
		if (CurrTick == 0 || PrevTick == 0)
		{
			return false;
		}
		OutA = Prev;
		OutB = Curr;
		const double RenderTick = SimSeconds * TicksPerSecond - 1.0;
		OutAlpha = FMath::Clamp(RenderTick - double(PrevTick), 0.0, 1.0);
		return true;
	}

private:
	mutable FCriticalSection Mutex;
	T Prev, Curr;
	uint64 PrevTick = 0, CurrTick = 0;
};
