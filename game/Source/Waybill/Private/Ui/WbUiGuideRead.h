// The first-game guide (docs/ui/guide.md): what the subsystem tells it each frame about the building the player did.
#pragma once

#include "CoreMinimal.h"
#include "Ui/WbUi.h"

/**
 * Copies the world tool's counters into the interface for the guide: pieces handed in per tool, signals placed, track
 * joined to track. build-lead's FWbBuildState grows these tonight; until it has them the guide reads what it can
 * (bLaying's rising edge for the tool in hand) and leaves the rest unknown (-1).
 */
template <typename TState>
void WbGuideReadBuild(FWbUi& Ui, const TState& St, uint8 TrackToolIndex)
{
	if constexpr (requires { St.Built[0]; St.SignalsBuilt; St.JoinsBuilt; })
	{
		for (int32 i = 0; i < 32; ++i) { Ui.GuideBuilt[i] = St.Built[i]; }
		Ui.GuideSignals = St.SignalsBuilt;
		Ui.GuideJoins = St.JoinsBuilt;
		Ui.bGuideCounters = true;
	}
	else
	{
		// Without the counters: a line plan handed in while the track tool is in hand counts as track laid.
		if (St.bLaying && !Ui.bGuideWasLaying && Ui.Tool == TEXT("track")) { ++Ui.GuideBuilt[TrackToolIndex]; }
		if (St.bLaying && !Ui.bGuideWasLaying && Ui.Tool == TEXT("signal")) { Ui.GuideSignals = FMath::Max(Ui.GuideSignals, 0) + 1; }
	}
	// A drag that leaves the line or comes back to it (not one that only continues it): the ends of a passing loop.
	if (St.bLaying && !Ui.bGuideWasLaying && Ui.Tool == TEXT("track") && (Ui.GuideLastJoins.Contains(TEXT("branch")) || Ui.GuideLastJoins.Contains(TEXT("joins")))) { ++Ui.GuideLoopDrags; }
	if (St.bHasPlan) { Ui.GuideLastJoins = St.Joins; }
	Ui.bGuideWasLaying = St.bLaying;
	Ui.GuideJoinsLive = St.bHasPlan ? St.Joins : FString();
	Ui.bGuidePlanOk = St.bHasPlan && St.bOk;
}
