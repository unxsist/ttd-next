// "First steps" (signals-game, round 3): a calm list of things to try on a new map that ticks itself off, read from
// the game's state only (no rule, no reward). Seven steps in order, the next one shown when the last is done; the card
// is drawn by the interface (Ui/WbHandbook.cpp, FWbHud::StepsCard) in the hint area.
#pragma once

#include "CoreMinimal.h"
#include "WbCore.h"

class UWbGame;

class WAYBILL_API FWbSteps
{
public:
	static constexpr int32 Count = 7;
	/** A new map or a load: back to step 1 (a loaded game, Seed 0, shows no steps: the demo railway). */
	void Reset();
	/** Once a core tick: checks the current step (and the ones after it, in order). */
	void Tick(UWbGame* Game, int32 CrashesSeen);
	int32 NumDone() const { return Done; }
	bool AllDone() const { return Done >= Count; }
	/** The step's sentence and its handbook page (English; the draw layer translates). */
	static const TCHAR* Text(int32 Step);
	static const TCHAR* Page(int32 Step);
	static const TCHAR* Closing() { return TEXT("That is the whole of step 1. Cargo and money come next."); }
	/** Seconds since the last step was done (the closing line shows a while, then the card goes). */
	double FinishedAt = -1.0;
	bool bFolded = false;
	bool bMenu = false;

private:
	bool Check(int32 Step, UWbGame* Game, int32 CrashesSeen);
	/** Track components: per tile the id of the network it belongs to (0 no track), worked out when the map changes. */
	void Components(const wbg::Core& C);
	int32 CompOf(int32 X, int32 Y) const { return X < 0 || Y < 0 || X >= W || Y >= H ? 0 : Comp[Y * W + X]; }
	TArray<int32> Comp;
	int32 W = 0, H = 0;
	uint64 CompRevision = ~0ull;
	int32 Done = 0;
	int32 LineComp = 0;             // the network of the two stations of step 2
	int32 CrashBase = -1;           // crashes seen when step 6 began
	TMap<uint32, TSet<uint32>> Visited;     // per train, the stations it has stood at
};
