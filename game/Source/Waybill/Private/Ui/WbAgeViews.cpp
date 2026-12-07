// Step 2b (ui-age): what the age's cards read, gathered from WbChain.h in one place (see Ui/WbPanels.h, FWbAge*).
// Every card of Ui/WbDock.cpp, Ui/WbResearchUi.cpp, Ui/WbWorldChips.cpp and Ui/WbSaveUi.cpp asks here, so a view
// game-age adds or renames is wired once. Chain and age data come through WbChain.h only, never the core.
#include "Ui/WbPanels.h"
#include "WbChain.h"
#include "WbGame.h"
#include "Engine/Texture2D.h"

namespace WbAge
{
	FWbAgeSite Site(const FWbChain& Ch, const FWbSite& S)
	{
		FWbAgeSite Out;
		Out.bDormant = S.bDormant || S.Stall == uint8(EWbStall::Dormant);
		Out.LockNode = S.LockedBy;
		Out.LockPicture = S.LockedPicture;
		for (const FWbNode& N : Ch.Nodes()) { if (N.Id == S.LockedBy) { Out.LockName = N.Name; if (Out.LockPicture.IsNone()) { Out.LockPicture = N.Picture; } } }
		// the one input it stands for: only while it has some of another (with nothing at all the plain "no input" holds)
		if (S.Lacks.Num() > 0 && (S.Stall == uint8(EWbStall::LacksInput) || S.Stall == uint8(EWbStall::NoInput))) { Out.MissingGood = S.Lacks[0]; }
		return Out;
	}

	FWbAgeTrain Train(UWbGame* Game, uint32 Train)
	{
		FWbAgeTrain Out;
		const FWbChain& Ch = Game->Chain();
		Out.bCrawl = Ch.IsCrawling(Train);
		const FWbTrainCargo Cg = Ch.TrainCargo(Train);
		Out.bBurns = Cg.bBurns;
		Out.Fuel = Cg.FuelGood;
		Out.FuelPicture = Cg.FuelPicture;
		Out.PerMinute = Cg.BurnPerMinute;
		Out.Per100Tiles = Cg.BurnPer100Tiles;
		Out.bCrawl |= Cg.bCrawling;
		return Out;
	}

	bool Crawls(UWbGame* Game, uint32 Train) { return Game->Chain().IsCrawling(Train); }

	bool Burns(UWbGame* Game, uint8 VehicleKind, FName& OutFuelPicture)
	{
		const FWbVehicleInfo* V = Game->Chain().Vehicle(VehicleKind);
		if (!V || !V->bBurns) { return false; }
		OutFuelPicture = V->FuelPicture;
		return true;
	}

	static void Fill(UWbGame* Game, const FWbTown& T, FWbAgeTown& Out)
	{
		const FWbChain& Ch = Game->Chain();
		Out.Id = T.Id;
		Out.Name = T.Name;
		Out.Picture = T.Picture;
		Out.Anchor = T.Anchor;
		Out.Tiles = T.Tiles;
		Out.Houses = T.Houses;
		Out.People = T.Size;
		Out.Size = int32(T.Tier);
		Out.NextAt = T.NextTierAt;
		Out.TierProgress = T.TierProgress;
		Out.Growth = T.Growth;
		Out.Pace = T.Pace;
		Out.bGrowing = T.Pace > 0;
		Out.Building = T.Sites.Num();
		Out.PaxWaiting = T.Waiting;
		Out.PaxIn = T.Arrived;
		Out.PaxOut = T.Left;
		Out.PaxPerMinute = T.PassengersPerMinute;
		Out.Room = T.Room; Out.bWaits = T.bWaits; Out.GiftLeft = T.GiftLeft; Out.bBlocked = T.bBlocked; Out.bHemmedIn = T.bHemmedIn;     // 3d
		const TArray<FWbSite>& Sites = Ch.Sites();
		for (int32 Si : T.Stations) { if (Sites.IsValidIndex(Si)) { Out.Stations.Add(Sites[Si].Id); } }
		// what it wants: passengers carried first (always asked), then the goods its node opens
		{
			FWbAgeWant Wn;
			Wn.Good = Ch.GoodIndex(TEXT("passengers"));
			const FWbGood* Gd = Ch.Good(Wn.Good);
			Wn.Picture = Gd ? Gd->Picture : FName(TEXT("good_passengers"));
			Wn.bServed = T.PassengersPerMinute > 0.01f;
			Wn.Fed = FMath::Clamp(T.PassengersPerMinute / 20.0f, Wn.bServed ? 0.08f : 0.0f, 1.0f);
			Wn.Got = T.Arrived + T.Left;
			Out.Wants.Add(Wn);
		}
		for (const FWbTownWant& W : T.Wants)
		{
			FWbAgeWant Wn;
			Wn.Good = W.Good;
			Wn.Picture = W.Picture;
			Wn.bLocked = !W.bOpen;
			Wn.LockPicture = W.LockedPicture;
			for (const FWbNode& N : Ch.Nodes()) { if (N.Id == W.LockedBy) { Wn.LockName = N.Name; if (Wn.LockPicture.IsNone()) { Wn.LockPicture = N.Picture; } } }
			Wn.Fed = W.Fed;
			Wn.Got = W.Got;
			Wn.bServed = W.Fed > 0.02f;
			Out.Wants.Add(Wn);
			Out.bWantsUnmet |= W.bOpen && !Wn.bServed;
		}
	}

	TArray<FWbAgeTown> Towns(UWbGame* Game)
	{
		TArray<FWbAgeTown> Out;
		for (const FWbTown& T : Game->Chain().Towns()) { Fill(Game, T, Out.AddDefaulted_GetRef()); }
		return Out;
	}

	bool Town(UWbGame* Game, uint32 Id, FWbAgeTown& Out)
	{
		const FWbTown* T = Game->Chain().Town(Id);
		if (!T) { return false; }
		Fill(Game, *T, Out);
		return true;
	}

	FWbAgeTree Tree(const FWbChain& Ch)
	{
		FWbAgeTree Out;
		Out.Age = FMath::Clamp(Ch.Age(), 0, 5);
		for (const FWbAge& A : Ch.Ages()) { if (A.Index >= 0 && A.Index < 6) { Out.AgePicture[A.Index] = A.Picture; Out.bAgeDone[A.Index] = A.bDone; } }
		// the gate: the node that closes the age being played
		for (const FWbNode& N : Ch.Nodes())
		{
			if (N.bGate && (N.Age == Out.Age || Out.Gate < 0)) { Out.Gate = N.Index; Out.GateCol = N.Cell.X; }
		}
		if (Out.Gate < 0)
		{
			for (const FWbNode& N : Ch.Nodes()) { if (N.Id == FName(TEXT("next_age")) || N.Id == FName(TEXT("age2"))) { Out.Gate = N.Index; Out.GateCol = N.Cell.X; } }
		}
		return Out;
	}

	bool NextStep(const FWbChain& Ch, int32 NodeIndex, TArray<FName>& OutPictures)
	{
		// the guide's step for the node being worked on (the core's next_step through FWbChain::Guide), as pictures:
		// what to take in hand (the tray's tile, else the bar's button), then what it is about (a pit, a town, a good)
		const FWbGuide& G = Ch.Guide();
		if (G.Step.IsNone() || G.Node != NodeIndex) { return false; }
		auto Add = [&](FName P) { if (!P.IsNone() && FWbUiPictures::Get().Has(P)) { OutPictures.AddUnique(P); } };
		const FString U = (!G.Tile.IsNone() ? G.Tile : G.Button).ToString();
		if (U.StartsWith(TEXT("buy_"))) { if (const FWbVehicleInfo* V = Ch.Vehicle(uint8(FCString::Atoi(*U.RightChop(4))))) { Add(V->Picture); } }
		else if (U.StartsWith(TEXT("works_kind_"))) { const int32 K = FCString::Atoi(*U.RightChop(11)); if (Ch.WorksKinds().IsValidIndex(K)) { Add(Ch.WorksKinds()[K].Picture); } }
		else if (U.StartsWith(TEXT("open_depot_")) || U == TEXT("trains")) { Add(TEXT("pic_trains")); }
		else if (U.StartsWith(TEXT("tool_"))) { Add(FName(*U)); }
		for (const FWbGuideRing& R : G.Rings) { Add(R.Picture); }
		if (!G.Good.IsNone())
		{
			if (FWbUiPictures::Get().Has(G.Good)) { Add(G.Good); }
			else if (const FWbGood* Gd = Ch.Good(Ch.GoodIndex(G.Good))) { Add(Gd->Picture); }
		}
		return OutPictures.Num() > 0;
	}

	TArray<FWbAgeSave> Saves(UWbGame* Game)
	{
		TArray<FWbAgeSave> Out;
		FWbChain& Ch = Game->Chain();
		const TArray<FWbSaveSlot>& All = Ch.Saves();
		for (int32 i = 0; i < All.Num(); ++i)
		{
			const FWbSaveSlot& S = All[i];
			FWbAgeSave& Sv = Out.AddDefaulted_GetRef();
			Sv.Slot = i;
			Sv.Id = S.Id;
			Sv.bAuto = S.bAuto;
			Sv.bUsed = S.bUsed;
			Sv.bLoadable = S.bLoadable;
			Sv.Age = S.Age;
			Sv.PlayedSeconds = S.Hours * 3600.0;
			Sv.When = S.When;
			Sv.Name = S.Name;
			Sv.bLatest = S.bLatest;
			Sv.Trains = S.Trains;
			for (int32 k = 0; k < 3; ++k) { Sv.Stock[k] = S.Stock[k]; }
			Sv.Tex = S.bUsed ? Ch.SavePicture(S.Id) : nullptr;
		}
		return Out;
	}

	bool Saved(UWbGame* Game, double& OutSince, bool& bOutAuto)
	{
		const FWbChain& Ch = Game->Chain();
		OutSince = FPlatformTime::Seconds() - Ch.LastSavedAt();
		bOutAuto = Ch.WasLastSaveAuto();
		return OutSince >= 0.0 && OutSince < 3.0;
	}

	bool SaveScreenAsked(UWbGame* Game) { return Game->Chain().IsSaveOpen(); }
	void SaveScreenClosed(UWbGame* Game) { if (Game->Chain().IsSaveOpen()) { Game->Chain().Action(TEXT("save_close")); } }

	static FName SlotId(UWbGame* Game, int32 Slot)
	{
		const TArray<FWbSaveSlot>& All = Game->Chain().Saves();
		return All.IsValidIndex(Slot) ? All[Slot].Id : NAME_None;
	}
	// game-age's actions: save_slot_<n>, load_slot_<n> / load_auto_<n>, save_delete_<id>
	void SaveInto(UWbGame* Game, int32 Slot) { const FName Id = SlotId(Game, Slot); if (!Id.IsNone()) { Game->Action(FName(*(TEXT("save_") + Id.ToString()))); } }
	void SaveLoad(UWbGame* Game, int32 Slot) { const FName Id = SlotId(Game, Slot); if (!Id.IsNone()) { Game->Action(FName(*(TEXT("load_") + Id.ToString()))); } }
	void SaveDelete(UWbGame* Game, int32 Slot) { const FName Id = SlotId(Game, Slot); if (!Id.IsNone()) { Game->Action(FName(*(TEXT("save_delete_") + Id.ToString()))); } }
}
