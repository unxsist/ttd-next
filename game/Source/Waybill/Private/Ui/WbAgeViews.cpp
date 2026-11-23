// Step 2b (ui-age): what the age's cards read, gathered from WbChain.h in one place (see Ui/WbPanels.h, FWbAge*).
// Every card of Ui/WbDock.cpp, Ui/WbResearchUi.cpp, Ui/WbWorldChips.cpp and Ui/WbSaveUi.cpp asks here, so a view
// game-age adds or renames is wired once. Chain and age data come through WbChain.h only, never the core.
#include "Ui/WbPanels.h"
#include "WbChain.h"
#include "WbGame.h"

namespace WbAge
{
	FWbAgeSite Site(const FWbChain& Ch, const FWbSite& S)
	{
		FWbAgeSite Out;
		return Out;
	}

	FWbAgeTrain Train(UWbGame* Game, uint32 Train)
	{
		FWbAgeTrain Out;
		return Out;
	}

	bool Burns(UWbGame* Game, uint8 VehicleKind, FName& OutFuelPicture)
	{
		return false;
	}

	TArray<FWbAgeTown> Towns(UWbGame* Game)
	{
		TArray<FWbAgeTown> Out;
		return Out;
	}

	bool Town(UWbGame* Game, uint32 Id, FWbAgeTown& Out)
	{
		for (const FWbAgeTown& T : Towns(Game)) { if (T.Id == Id) { Out = T; return true; } }
		return false;
	}

	FWbAgeTree Tree(const FWbChain& Ch)
	{
		FWbAgeTree Out;
		// the gate: the node that closes the age (the core's "next_age"), in the last column
		for (const FWbNode& N : Ch.Nodes())
		{
			if (N.Id == FName(TEXT("next_age")) || N.Id == FName(TEXT("age2"))) { Out.Gate = N.Index; Out.GateCol = N.Cell.X; }
		}
		return Out;
	}

	TArray<FWbAgeSave> Saves(UWbGame* Game)
	{
		TArray<FWbAgeSave> Out;
		return Out;
	}

	bool Autosaving(UWbGame* Game, double& OutSince)
	{
		OutSince = 0.0;
		return false;
	}

	void SaveInto(UWbGame* Game, int32 Slot) {}
	void SaveLoad(UWbGame* Game, int32 Slot) {}
	void SaveDelete(UWbGame* Game, int32 Slot) {}
}
