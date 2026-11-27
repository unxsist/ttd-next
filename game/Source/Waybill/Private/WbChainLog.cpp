// s3c: the guide becomes a log (the notes of step 3c-after-m16, part A).
//
// The guide still works out where the player stands (FillGuide, WbChainFirst.cpp, WbChainAge.cpp); here that knowledge
// becomes lines of words, and every lead (button, glow, ring, ghost, dotted way, glide) is taken off what the screen
// sees (StripLeads). A goal names the place and the good; a met goal turns into its done form; a wait or a refusal says
// why. English here; the language table's patterns draw them in Dutch (Content/Ui/Lang/nl_3c_log.txt).

#include "WbChain.h"
#include "WbAudio.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTune.h"

namespace
{
	/** The first line's basics, in the order a player can follow; the guide's step names where he stands. */
	struct FBasic { const TCHAR* Key; const TCHAR* Goal; const TCHAR* Done; };
	const FBasic GBasics[] = {
		{ nullptr, nullptr, nullptr },
		{ TEXT("b_camp"), TEXT("Build a station at the logging camp"), TEXT("Station built at the logging camp") },
		{ TEXT("b_mill"), TEXT("Build a station at the sawmill"), TEXT("Station built at the sawmill") },
		{ TEXT("b_track"), TEXT("Connect the two stations with track"), TEXT("The two stations are connected") },
		{ TEXT("b_depot"), TEXT("Build a depot beside the line"), TEXT("Depot built") },
		{ TEXT("b_train"), TEXT("Add a train for logs at the depot"), TEXT("Train for logs added") },
		{ TEXT("b_orders"), TEXT("Send the train between the two stations"), TEXT("Train 1 runs between the camp and the sawmill") },
		{ TEXT("b_planks"), TEXT("Deliver logs to the sawmill: it makes timber"), TEXT("First timber made") },
	};
	constexpr int32 GBasicsN = UE_ARRAY_COUNT(GBasics) - 1;
	/** The second age's first works chain (the brick chain), the same way: its goals name the clay pit and the brickworks. */
	const FBasic GBricks[] = {
		{ nullptr, nullptr, nullptr },
		{ TEXT("c_pit"), TEXT("Build a station at a clay pit"), TEXT("Station built at the clay pit") },
		{ TEXT("c_works"), TEXT("Build a station at the brickworks"), TEXT("Station built at the brickworks") },
		{ TEXT("c_track"), TEXT("Connect the clay pit's station and the brickworks' station"), TEXT("The clay line is connected") },
		{ TEXT("c_depot"), TEXT("Build a depot beside the clay line"), TEXT("Depot built by the clay line") },
		{ TEXT("c_train"), TEXT("Add a train for clay at that depot"), TEXT("Train for clay added") },
		{ TEXT("c_orders"), TEXT("Send the clay train between its two stations"), TEXT("The clay train runs") },
		{ TEXT("c_bricks"), TEXT("Deliver clay to the brickworks: it makes bricks"), TEXT("First bricks made") },
	};

	int32 BasicOf(FName Step)
	{
		const FString S = Step.ToString();
		if (S == TEXT("serve_camp")) { return 1; }
		if (S == TEXT("place_sawmill") || S == TEXT("place_brickworks") || S == TEXT("serve_works")) { return 2; }
		if (S == TEXT("lay_track")) { return 3; }
		if (S == TEXT("build_depot")) { return 4; }
		if (S == TEXT("buy_train") || S == TEXT("add_wagons")) { return 5; }
		if (S == TEXT("set_orders") || S == TEXT("cure_orders") || S == TEXT("start_train")) { return 6; }
		if (S == TEXT("first_wait")) { return 7; }
		return 0;
	}
}

FWbLogLine* FWbChain::LogFind(const FString& Key)
{
	for (FWbLogLine& L : LogV) { if (L.Key == Key) { return &L; } }
	return nullptr;
}

void FWbChain::LogPut(const FString& Key, const FString& Text, bool bGoal, bool bAlert, const FVector* Place)
{
	if (FWbLogLine* L = LogFind(Key))
	{
		// a line that is there: its words may change (a count, a reason), it comes back if it was done
		if (L->Text != Text || L->bDone) { L->Text = Text; L->bDone = false; }
		if (Place) { L->Place = *Place; L->bPlace = true; }
		return;
	}
	FWbLogLine L;
	L.Key = Key; L.Text = Text; L.bGoal = bGoal; L.bAlert = bAlert; L.At = FPlatformTime::Seconds();
	if (Place) { L.Place = *Place; L.bPlace = true; }
	LogV.Add(L);
	if (LogV.Num() > 40) { LogV.RemoveAt(0); }
	++LogSerialV;
	UE_LOG(LogWb, Display, TEXT("LogWb: log: %s"), *Text);
	if (bLogPrimedV) { UWbAudio::Ui(EWbUiSound::Button, NAME_None, 1, 0.08f); }     // a quiet tick, from the panel's side
}

void FWbChain::LogDone(const FString& Key, const FString& DoneText)
{
	FWbLogLine* L = LogFind(Key);
	if (!L || L->bDone) { return; }
	L->bDone = true;
	L->Text = DoneText;
	L->At = FPlatformTime::Seconds();
	UE_LOG(LogWb, Display, TEXT("LogWb: log done: %s"), *DoneText);
}

void FWbChain::LogRefusal(const FString& Reason)
{
	if (Reason.IsEmpty()) { return; }
	// one refusal line at a time, the latest (the same reason twice is one line)
	for (int32 i = LogV.Num() - 1; i >= 0; --i) { if (LogV[i].Key == TEXT("refused") && LogV[i].Text != Reason) { LogV.RemoveAt(i); } }
	LogPut(TEXT("refused"), Reason, false, true);
	if (FWbLogLine* L = LogFind(TEXT("refused"))) { L->At = FPlatformTime::Seconds(); }
}

FString FWbChain::TrainWaitReason(uint32 Train) const
{
	if (!Game) { return FString(); }
	const wbg::Core& C = Game->Core();
	const wbg::TrainInfo I = C.train(Train);
	if (!I.id || I.stopped) { return FString(); }
	const FString W = UTF8_TO_TCHAR(C.wait_text(Train).c_str());
	if (I.depot && W.StartsWith(TEXT("Waiting in the depot")))
	{
		// the case (M16): a copy started on a line without signals; three presses of Start, no reason
		if (Lock(TEXT("tool_signal")).bLocked)
		{
			return FString::Printf(TEXT("Train %u waits in the depot: this line can hold one train. Unlock Signalling in Research, then place signals."), Train);
		}
		return FString::Printf(TEXT("Train %u waits in the depot: another train holds its line. Place signals on the line so two trains can use it."), Train);
	}
	if (I.status == wbg::TrainStatus::NoWay || I.status == wbg::TrainStatus::NoWayDepot || I.lost)
	{
		return FString::Printf(TEXT("Train %u finds no way: the track to its next stop is not joined."), Train);
	}
	if (I.crawling) { return FString::Printf(TEXT("Train %u crawls: there is no coal in the stock for its engine."), Train); }
	if (!W.IsEmpty() && W.StartsWith(TEXT("Waiting at a signal"))) { return FString::Printf(TEXT("Train %u waits at a red signal: another train holds the line ahead."), Train); }
	if (!W.IsEmpty() && W.StartsWith(TEXT("Waiting for")) && W.Contains(TEXT("clear the line ahead"))) { return FString::Printf(TEXT("Train %u waits: another train holds the line ahead."), Train); }
	if (!W.IsEmpty() && W.StartsWith(TEXT("Waiting for a free platform"))) { return FString::Printf(TEXT("Train %u waits for a free platform."), Train); }
	return FString();
}

void FWbChain::StripLeads(FWbGuide& Gd) const
{
	// nothing on the map or the bar lights up because of the guide: no button, glow, ring, pin, ghost, dotted way, glide,
	// no count on a control; the step's name stays (what the scripts and the log read)
	Gd.Button = NAME_None; Gd.Tile = NAME_None; Gd.Glow.Reset(); Gd.Rings.Reset();
	Gd.CmdKind = 0; Gd.CmdGhost = NAME_None; Gd.CmdTiles = FIntRect();
	Gd.bGhost = false; Gd.GhostKind = 0;
	Gd.HintCmds.Reset(); Gd.bHintLine = false;
	Gd.HidKind = 0; Gd.HidHint.Reset();
	Gd.bGoTo = false;
	Gd.PayGood = -1; Gd.PayFor = NAME_None;
	Gd.Links.Reset(); Gd.bFirst = false;
}

void FWbChain::UpdateLog()
{
	if (!Game || bSandbox || bStandIn) { return; }
	const wbg::Core& C = Game->Core();
	const FWbGuide& G = GuideFullV;
	const double Now = FPlatformTime::Seconds();
	auto PlaceOfRing = [&G](int32 I, FVector& Out) { if (G.Rings.IsValidIndex(I)) { Out = G.Rings[I].World; return true; } return false; };

	// ---- a grown game loads with its basics behind it: no first-line lines then ----
	if (!bLogPrimedV)
	{
		bLogPrimedV = true;
		if (bBrickDone) { BricksV = 99; }
		if (bFirstDone || AgeV > 0) { BasicsV = 99; bResearchToldV = true; for (const FWbNode& N : NodesV) { if (N.State == EWbNodeState::Open) { NodesOpenSeenV.Add(N.CoreId); } } }
	}

	// ---- 1. the first line, goal by goal ----
	if (BasicsV < 99 && AgeV == 0)
	{
		const int32 At = bFirstDone ? GBasicsN + 1 : BasicOf(G.Step);
		if (At > BasicsV)
		{
			for (int32 k = FMath::Max(1, BasicsV); k < At && k <= GBasicsN; ++k)
			{
				if (!LogFind(GBasics[k].Key)) { LogPut(GBasics[k].Key, GBasics[k].Goal, true, false); }
				LogDone(GBasics[k].Key, GBasics[k].Done);
			}
			BasicsV = At;
			if (At <= GBasicsN)
			{
				FVector P;
				const bool bP = PlaceOfRing(0, P);
				LogPut(GBasics[At].Key, GBasics[At].Goal, true, false, bP ? &P : nullptr);
			}
		}
		// a map without works on it (old saves, scripts): the second goal is placing the sawmill first
		if (BasicsV == 2) { LogPut(GBasics[2].Key, G.Step == FName(TEXT("place_sawmill")) ? FString(TEXT("Place a sawmill near the line from the camp")) : FString(GBasics[2].Goal), true, false); }
		// the line's place follows the guide's ring once it has one (a ring may come a moment later than the step)
		if (BasicsV >= 1 && BasicsV <= GBasicsN)
		{
			if (FWbLogLine* L = LogFind(GBasics[BasicsV].Key)) { FVector P; if (!L->bPlace && PlaceOfRing(0, P)) { L->Place = P; L->bPlace = true; } }
		}
	}

	// ---- 1b. the second age's brick chain, the same way (the guide leads it from the turn until the first bricks) ----
	if (BricksV < 99 && AgeV >= 1 && bFirstDone)
	{
		const int32 At = bBrickDone ? GBasicsN + 1 : BasicOf(G.Step);
		if (At > BricksV)
		{
			for (int32 k = FMath::Max(1, BricksV); k < At && k <= GBasicsN; ++k)
			{
				if (!LogFind(GBricks[k].Key)) { LogPut(GBricks[k].Key, GBricks[k].Goal, true, false); }
				LogDone(GBricks[k].Key, GBricks[k].Done);
			}
			BricksV = At;
			if (At <= GBasicsN) { FVector P; const bool bP = PlaceOfRing(0, P); LogPut(GBricks[At].Key, GBricks[At].Goal, true, false, bP ? &P : nullptr); }
		}
		if (BricksV == 2 && G.Step == FName(TEXT("place_brickworks"))) { LogPut(GBricks[2].Key, TEXT("Place a brickworks near a clay pit"), true, false); }
		if (BricksV >= 1 && BricksV <= GBasicsN) { if (FWbLogLine* L = LogFind(GBricks[BricksV].Key)) { FVector P; if (!L->bPlace && PlaceOfRing(0, P)) { L->Place = P; L->bPlace = true; } } }
	}

	// ---- 2. research: what it is (once), the goal being worked on, a node unlocked, a node to choose ----
	const bool bLineRuns = BasicsV >= 7;
	if (bLineRuns && !bResearchToldV)
	{
		bResearchToldV = true;
		LogPut(TEXT("f_research"), TEXT("Research: each node opens new things once its goals are met (the card under this log)"), false, false);
	}
	if (bLineRuns || BasicsV >= 99)
	{
		for (const FWbNode& N : NodesV)
		{
			if (N.State != EWbNodeState::Open || NodesOpenSeenV.Contains(N.CoreId)) { continue; }
			NodesOpenSeenV.Add(N.CoreId);
			++ResearchNewsV;
			const FString K = FString::Printf(TEXT("node_%u"), N.CoreId);
			if (!LogFind(K)) { LogPut(K, FString::Printf(TEXT("Research goal: %s"), *N.Name), true, false); }
			LogDone(K, N.Id == FName(TEXT("signalling")) ? FString(TEXT("Signalling unlocked: signals let two trains share a line")) : FString::Printf(TEXT("%s unlocked"), *N.Name));
		}
		if (const FWbNode* Sn = SelectedNode())
		{
			if (Sn->State != EWbNodeState::Open)
			{
				const FString K = FString::Printf(TEXT("node_%u"), Sn->CoreId);
				LogPut(K, FString::Printf(TEXT("Research goal: %s"), *Sn->Name), true, false);
			}
			if (FWbLogLine* Ch = LogFind(TEXT("choose"))) { if (!Ch->bDone) { LogDone(TEXT("choose"), FString::Printf(TEXT("Research goal chosen: %s"), *Sn->Name)); } }
		}
		else
		{
			bool bReady = false;
			for (const FWbNode& N : NodesV) { bReady |= N.State == EWbNodeState::Ready; }
			if (bReady) { LogPut(TEXT("choose"), TEXT("A research node can be chosen: open Research"), true, false); }
		}
	}
	// the research button's count: nodes opened since the screen was last open, and one when a node waits to be chosen
	if (bResearchOpen) { ResearchNewsV = 0; }
	{
		bool bChoose = false;
		if (!SelectedNode()) { for (const FWbNode& N : NodesV) { bChoose |= N.State == EWbNodeState::Ready; } }
		ResearchNewsV = FMath::Max(ResearchNewsV, bChoose ? 1 : 0);
	}

	// ---- 3. the second train on the first line (WaitingCopy): why it waits, then signals, then its Start ----
	{
		const FString S = G.Step.ToString();
		const FString Kc = FString::Printf(TEXT("train_%u"), G.Train);     // one line per train: the copy's reason changes in place
		if (G.Train && S == TEXT("copy_waits")) { LogPut(Kc, TrainWaitReason(G.Train).IsEmpty() ? FString::Printf(TEXT("Train %u waits in the depot: this line can hold one train. Unlock Signalling in Research, then place signals."), G.Train) : TrainWaitReason(G.Train), false, true); }
		if (G.Train && S == TEXT("signal_line"))
		{
			LogDone(Kc, FString::Printf(TEXT("Signalling is unlocked for train %u's line"), G.Train));
			FVector P; const bool bP = PlaceOfRing(0, P);
			LogPut(FString::Printf(TEXT("signals_%u"), G.Train), FString::Printf(TEXT("Place signals on the line of train %u so two trains can share it"), G.Train), true, false, bP ? &P : nullptr);
		}
		if (G.Train && S == TEXT("start_copy"))
		{
			LogDone(Kc, FString::Printf(TEXT("Signalling is unlocked for train %u's line"), G.Train));
			LogDone(FString::Printf(TEXT("signals_%u"), G.Train), TEXT("Signals placed on the line"));
			LogPut(FString::Printf(TEXT("start_%u"), G.Train), FString::Printf(TEXT("Start train %u: its line has signals now"), G.Train), true, false);
		}
	}

	// ---- 4. every train that waits or cannot work: its reason (and its line turns done when it runs again) ----
	for (const wbg::TrainInfo& I : C.train_infos())
	{
		if (!I.has_engine) { continue; }
		const FString Kw = FString::Printf(TEXT("train_%u"), I.id);
		// the copy the guide follows (3.) has its own words while it stands in its depot
		if (I.id == G.Train && I.stopped && (G.Step == FName(TEXT("copy_waits")) || G.Step == FName(TEXT("signal_line")) || G.Step == FName(TEXT("start_copy")))) { continue; }
		FString Why;
		if (const FWbTrainTrouble* T = TroublesV.Find(I.id))
		{
			if (T->bShown)
			{
				const FWbGood* Gg = Good(T->Good);
				const FString GoodName = Gg ? Gg->Name.ToLower() : FString(TEXT("goods"));
				switch (T->Kind)
				{
				case EWbTrouble::StuckGoods: Why = FString::Printf(TEXT("Train %u carries %s that no station on its route takes"), I.id, *GoodName); break;
				case EWbTrouble::NothingToCarry: Why = FString::Printf(TEXT("Train %u carries nothing: its wagons do not fit the %s at its stations"), I.id, *GoodName); break;
				case EWbTrouble::NoRoute: Why = FString::Printf(TEXT("Train %u needs two stations in its orders"), I.id); break;
				default: break;
				}
			}
		}
		if (Why.IsEmpty())
		{
			// held a few seconds, so a train passing a junction never makes a line come and go
			const FString R = TrainWaitReason(I.id);
			const bool bLost = I.lost || I.status == wbg::TrainStatus::NoWay || I.status == wbg::TrainStatus::NoWayDepot;
			if (bLost && !I.stopped) { double& S0 = LostSinceV.FindOrAdd(I.id, Now); if (Now - S0 < 6.0) { continue; } }
			else { LostSinceV.Remove(I.id); }
			if (!R.IsEmpty())
			{
				// a red signal or a busy line ahead is normal running: said only when it holds a train a while
				const bool bBrief = R.Contains(TEXT("red signal")) || R.Contains(TEXT("holds the line ahead")) || R.Contains(TEXT("free platform"));
				if (!bBrief || LogFind(Kw)) { Why = R; }
			}
		}
		if (!Why.IsEmpty()) { LogPut(Kw, Why, false, true); }
		else if (FWbLogLine* L = LogFind(Kw)) { if (!L->bDone) { LogDone(Kw, FString::Printf(TEXT("Train %u runs again"), I.id)); } }
	}

	// ---- 5. a wait for goods (a purchase the stock cannot pay yet): the good and the count in the line ----
	if (G.PayGood >= 0 && G.PayNeed > 0)
	{
		const FWbGood* Gg = Good(G.PayGood);
		const FString Name = Gg ? Gg->Name : FString(TEXT("Goods"));
		LogPut(FString::Printf(TEXT("wait_%d"), G.PayGood), FString::Printf(TEXT("Waiting for %s: %lld / %lld"), *Name.ToLower(), (long long)FMath::Min(G.PayHave, G.PayNeed), (long long)G.PayNeed), false, false);
	}
	for (FWbLogLine& L : LogV)
	{
		if (!L.Key.StartsWith(TEXT("wait_")) || L.bDone) { continue; }
		const int32 Gi = FCString::Atoi(*L.Key.RightChop(5));
		if (G.PayGood != Gi)
		{
			const FWbGood* Gg = Good(Gi);
			L.bDone = true; L.At = Now; L.Text = FString::Printf(TEXT("Enough %s now"), Gg ? *Gg->Name.ToLower() : TEXT("goods"));
		}
	}

	// ---- the panel keeps the last lines: done lines fall away first ----
	while (LogV.Num() > 24)
	{
		int32 Drop = 0;
		for (int32 i = 0; i < LogV.Num(); ++i) { if (LogV[i].bDone || !LogV[i].bGoal) { Drop = i; break; } }
		LogV.RemoveAt(Drop);
	}
}
