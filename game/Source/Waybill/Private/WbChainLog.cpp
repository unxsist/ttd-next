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
		if (L->bDone) { ++LogReopenedV; L->At = FPlatformTime::Seconds(); UE_LOG(LogWb, Display, TEXT("LogWb: log again: %s"), *Text); }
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
	if (const FString* Jam = JamTextV.Find(Train)) { return *Jam; }     // s3d-b: trains that wait for each other: what frees them
	const FString W = UTF8_TO_TCHAR(C.wait_text(Train).c_str());
	// s3c-c (the newcomer, r30: "Train 2 runs again" ten times in 75 s while it stood in its depot): a started train still
	// inside its depot waits there, whatever kind of wait the core gives it this tick (the line, a way out, no safe place,
	// or none between two tries); held two seconds first, so a train that simply drives out says nothing
	const double* Held = HeldSinceV.Find(Train);
	const bool bInDepot = I.depot && !I.depot_moving;
	if (bInDepot && (W.StartsWith(TEXT("Waiting in the depot")) || (Held && FPlatformTime::Seconds() - *Held >= 2.0)))
	{
		// the case (M16): a copy started on a line without signals; three presses of Start, no reason
		if (Lock(TEXT("tool_signal")).bLocked)
		{
			return FString::Printf(TEXT("Train %u waits in the depot: this line can hold one train. Unlock Signalling in Research, then place signals."), Train);
		}
		// signals alone do not let two trains pass on one track: the place to pass is what the line lacks
		return FString::Printf(TEXT("Train %u waits in the depot: another train holds its line. Two trains on one line need a place to pass."), Train);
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
		// s3d-b (the newcomer: after a load the log showed the first step for a few seconds, and its click flew to the
		// camp): a game that has run a while (a save) is read for a moment and a half before the log says anything
		if (C.tick() > 300) { bLogSettledV = false; LogSettleAtV = Now + 1.5; }
	}
	if (!bLogSettledV)
	{
		if (Now < LogSettleAtV) { return; }
		bLogSettledV = true;
		if (bBrickDone) { BricksV = 99; }
		if (bFirstDone || AgeV > 0) { BasicsV = 99; bResearchToldV = true; }
		else
		{
			// in the first line still: its present goal alone (the ones behind it are not told again)
			const int32 At = BasicOf(G.Step);
			if (At > 0) { BasicsV = At; FVector P; const bool bP = PlaceOfRing(0, P); if (At <= GBasicsN) { LogPut(GBasics[At].Key, GBasics[At].Goal, true, false, bP ? &P : nullptr); } }
			bResearchToldV = At >= 7;
		}
		for (const FWbNode& N : NodesV) { if (N.State == EWbNodeState::Open) { NodesOpenSeenV.Add(N.CoreId); } }
		// asks served before: the how-line is not told again
		bAskToldV = C.asks_met() > 0 || AsksV.ContainsByPredicate([](const FWbAsk& A) { return !A.invitation; });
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
				// s3c-c (the newcomer: the card's "1/2" said nothing): what the node asks, in words and numbers that move
				const FString K = FString::Printf(TEXT("node_%u"), Sn->CoreId);
				FString T = FString::Printf(TEXT("Research goal: %s"), *Sn->Name);
				if (Sn->Deeds.Num() > 0 && Sn->Deeds.Num() <= 3)
				{
					T += TEXT(":");
					for (int32 d = 0; d < Sn->Deeds.Num(); ++d)
					{
						const FWbDeed& Dd = Sn->Deeds[d];
						FString Dt = Dd.Text;
						if (Dt.Len() > 1 && FChar::IsUpper(Dt[0]) && !FChar::IsUpper(Dt[1])) { Dt[0] = FChar::ToLower(Dt[0]); }     // in a sentence
						T += FString::Printf(TEXT("%s %d / %d %s"), d ? TEXT(",") : TEXT(""), FMath::Min(Dd.Have, Dd.Need), Dd.Need, *Dt);
					}
				}
				LogPut(K, T, true, false);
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

	// ---- 3. a second train on a line (s3c-c, the newcomer's stop): why it waits, then a place to pass, then its Start;
	// worked out from the trains and the track, so it is the same after a load ----
	if (AgeV == 0 && Now >= PassAtV) { PassAtV = Now + 0.5; UpdatePassing(Now); }     // twice a second: it walks the line's tiles
	// the track step: where the track does not join yet
	UpdateLooseEnd();

	// ---- 3b. s3d-b: trains that wait for each other ----
	if (Now >= JamAtV) { JamAtV = Now + 1.0; UpdateJams(Now); }

	// ---- 4. every train that waits or cannot work: its reason (and its line turns done when it runs again) ----
	for (const wbg::TrainInfo& I : C.train_infos())
	{
		if (!I.has_engine) { continue; }
		const FString Kw = FString::Printf(TEXT("train_%u"), I.id);
		// in a jam: the jam's one line says it (its own line of waiting goes)
		if (JamTextV.Contains(I.id)) { LogV.RemoveAll([&Kw](const FWbLogLine& X) { return X.Key == Kw; }); continue; }
		// held in its depot (started, not yet moving out): since when (TrainWaitReason says it after two seconds)
		if (I.depot && !I.depot_moving && !I.stopped) { HeldSinceV.FindOrAdd(I.id, Now); HeldTickV.FindOrAdd(I.id, C.tick()); } else { HeldSinceV.Remove(I.id); HeldTickV.Remove(I.id); }
		FString Why;
		if (const FWbTrainTrouble* T = TroublesV.Find(I.id))
		{
			if (T->bShown)
			{
				const FWbGood* Gg = Good(T->Good);
				const FString GoodName = Gg ? Gg->Name.ToLower() : FString(TEXT("goods"));
				switch (T->Kind)
				{
				case EWbTrouble::StuckGoods:
					// 3d: no place on its route asks for it now; a town elsewhere does (the line's click goes there)
					if (T->CureTown) { const FWbTown* Tw = Town(T->CureTown); Why = FString::Printf(TEXT("Train %u carries %s that no place on its route asks for now: %s asks for it"), I.id, *GoodName, Tw ? *Tw->Name : TEXT("another town")); }
					else { Why = FString::Printf(TEXT("Train %u carries %s that no station on its route takes"), I.id, *GoodName); }
					break;
				case EWbTrouble::NothingToCarry: Why = FString::Printf(TEXT("Train %u carries nothing: its wagons do not fit the %s at its stations"), I.id, *GoodName); break;
				case EWbTrouble::NoRoute: Why = FString::Printf(TEXT("Train %u needs two stations in its orders"), I.id); break;
				default: break;
				}
			}
		}
		bool bWaitsNow = !Why.IsEmpty();
		if (Why.IsEmpty())
		{
			// held a few seconds, so a train passing a junction never makes a line come and go
			const FString R = TrainWaitReason(I.id);
			bWaitsNow = !R.IsEmpty();
			const bool bLost = I.lost || I.status == wbg::TrainStatus::NoWay || I.status == wbg::TrainStatus::NoWayDepot;
			if (bLost && !I.stopped) { double& S0 = LostSinceV.FindOrAdd(I.id, Now); if (Now - S0 < 6.0) { continue; } }
			else { LostSinceV.Remove(I.id); }
			if (!R.IsEmpty())
			{
				// a red signal or a busy line ahead is normal running: said only when it holds a train a while
				// s3c-c: and only after twenty seconds of it, so a line with a passing loop never flips between waiting and
				// running at every red signal
				const bool bBrief = R.Contains(TEXT("red signal")) || R.Contains(TEXT("holds the line ahead")) || R.Contains(TEXT("free platform"));
				if (bBrief) { const double& B0 = BriefSinceV.FindOrAdd(I.id, Now); if (Now - B0 >= 20.0) { Why = R; } }
				else { BriefSinceV.Remove(I.id); Why = R; }
			}
			else { BriefSinceV.Remove(I.id); }
		}
		// it runs clear: out of its depot, started, nothing holding it; "runs again" only after five seconds of that
		const bool bClear = !bWaitsNow && !I.depot && !I.stopped;
		if (bClear) { ClearSinceV.FindOrAdd(I.id, Now); } else { ClearSinceV.Remove(I.id); }
		if (!Why.IsEmpty())
		{
			// 3d: a trouble whose cure is a town that asks: the line's click goes to that town
			FVector Tp; bool bTp = false;
			if (const FWbTrainTrouble* T = TroublesV.Find(I.id)) { if (T->bShown && T->CureTown) { if (const FWbTown* Tw = Town(T->CureTown)) { Tp = Tw->Anchor; bTp = true; } } }
			LogPut(Kw, Why, false, true, bTp ? &Tp : nullptr);
		}
		else if (FWbLogLine* L = LogFind(Kw))
		{
			const double Hold = L->Text.Contains(TEXT("in the depot")) ? 5.0 : 1.5;
			if (!L->bDone && I.stopped && !I.depot && L->bAlert) { LogDone(Kw, FString::Printf(TEXT("Train %u is stopped"), I.id)); }
			else if (!L->bDone && L->bAlert && bClear && Now - ClearSinceV.FindRef(I.id) >= Hold) { LogDone(Kw, FString::Printf(TEXT("Train %u runs again"), I.id)); }
		}
	}

	// ---- 4b. 3d: demand (rule 28): asks opened and met, towns stalled and released, the stock owing ----
	if (bDemandV) { UpdateDemandLog(Now); }

	// ---- 5. a wait for goods (a purchase the stock cannot pay yet): the good and the count in the line ----
	if (G.PayGood >= 0 && G.PayNeed > 0)
	{
		const FWbGood* Gg = Good(G.PayGood);
		const FString Name = Gg ? Gg->Name : FString(TEXT("Goods"));
		if (G.PayHave < 0) { LogPut(FString::Printf(TEXT("wait_%d"), G.PayGood), FString::Printf(TEXT("Waiting for %s: the stock owes %lld first"), *Name.ToLower(), (long long)-G.PayHave), false, false); }     // 3d
		else { LogPut(FString::Printf(TEXT("wait_%d"), G.PayGood), FString::Printf(TEXT("Waiting for %s: %lld / %lld"), *Name.ToLower(), (long long)FMath::Min(G.PayHave, G.PayNeed), (long long)G.PayNeed), false, false); }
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

namespace
{
	// edges: 0 W (x-1), 1 E (x+1), 2 S (y-1), 3 N (y+1); a piece's two edges (WE, SN, SW, SE, NW, NE)
	const uint8 GLogPieceEdges[6] = { 0x3, 0xC, 0x5, 0x6, 0x9, 0xA };
	const FIntPoint GLogEdgeStep[4] = { FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1) };
	uint8 LogEdgesOf(uint8 Pieces) { uint8 M = 0; for (int32 P = 0; P < 6; ++P) { if (Pieces & (1 << P)) { M |= GLogPieceEdges[P]; } } return M; }
	int32 LogBits(uint8 M) { int32 N = 0; for (; M; M &= M - 1) { ++N; } return N; }
	FIntRect StationBox(const wbg::StationView& V) { return FIntRect(V.lo_x, V.lo_y, V.hi_x + 1, V.hi_y + 1); }
	int32 BoxDist(const FIntRect& R, const FIntPoint& P)
	{
		const int32 Dx = P.X < R.Min.X ? R.Min.X - P.X : (P.X >= R.Max.X ? P.X - R.Max.X + 1 : 0);
		const int32 Dy = P.Y < R.Min.Y ? R.Min.Y - P.Y : (P.Y >= R.Max.Y ? P.Y - R.Max.Y + 1 : 0);
		return FMath::Max(Dx, Dy);
	}
	/** Platform lines side by side at a station (two: a second platform, a place where one train waits for the other). */
	int32 PlatformLines(const wbg::StationView& V)
	{
		TSet<int32> Lines;
		for (const wbg::PlatformView& P : V.tiles) { Lines.Add(P.axis == 0 ? P.y : P.x); }
		return Lines.Num();
	}
}

void FWbChain::UpdatePassing(double Now)
{
	// S3c-c (the newcomer, the notes of step 3c-newcomer, blocking 1): A line with a second train on it is a step of its
	// own until both its trains have run a while: what the line still lacks, in the player's words (two trains on one
	// track need a place to pass; what it has so far), the place the core's hint names for it, then Start.
	const wbg::Core& C = Game->Core();
	const std::vector<wbg::TrainInfo> Infos = C.train_infos();
	auto StationsOf = [&C](uint32 Id) { TArray<uint32> Out; for (const wbg::Order& O : C.orders(Id)) { if (O.kind == wbg::OrderKind::Station && O.target) { Out.AddUnique(O.target); } } return Out; };
	// the lines: trains that share a station
	struct FLine { TArray<const wbg::TrainInfo*> Trains; TArray<uint32> Stations; };
	TArray<FLine> Lines;
	for (const wbg::TrainInfo& I : Infos)
	{
		if (!I.has_engine) { continue; }
		const TArray<uint32> St = StationsOf(I.id);
		if (St.Num() < 2) { continue; }
		int32 Found = -1;
		for (int32 k = 0; k < Lines.Num() && Found < 0; ++k) { for (uint32 X : St) { if (Lines[k].Stations.Contains(X)) { Found = k; break; } } }
		if (Found < 0) { Found = Lines.AddDefaulted(); }
		Lines[Found].Trains.Add(&I);
		for (uint32 X : St) { Lines[Found].Stations.AddUnique(X); }
	}
	const bool bLocked = Lock(TEXT("tool_signal")).bLocked;
	const std::vector<wbg::Hint> Hints = C.hints();
	const std::vector<wbg::StationView> Views = C.station_views();
	for (const FLine& Ln : Lines)
	{
		if (Ln.Trains.Num() < 2) { continue; }
		// the second train: the newest one standing in a depot; and is another out on the line?
		const wbg::TrainInfo* Cp = nullptr;
		bool bOut = false;
		for (const wbg::TrainInfo* T : Ln.Trains)
		{
			if (T->depot && (!Cp || T->id > Cp->id)) { Cp = T; }
			if (!T->depot && !T->stopped) { bOut = true; }
		}
		// this line's step, if it has one already (keyed by its second train); a step begins with a second train standing
		// in a depot while another runs on the line
		FString Kp;
		for (const wbg::TrainInfo* T : Ln.Trains) { const FString K = FString::Printf(TEXT("pass_%u"), T->id); if (LogFind(K)) { Kp = K; } }
		if (Kp.IsEmpty() && (!Cp || !bOut)) { continue; }
		if (Kp.IsEmpty()) { Kp = FString::Printf(TEXT("pass_%u"), Cp->id); }
		const uint32 Id = uint32(FCString::Atoi(*Kp.RightChop(5)));
		const FString Kw = FString::Printf(TEXT("train_%u"), Id);
		if (bLocked)
		{
			// Signalling still shut: the copy waits (a started one says so in section 4, with the same words)
			if (Cp && Cp->stopped) { LogPut(FString::Printf(TEXT("train_%u"), Cp->id), FString::Printf(TEXT("Train %u waits in the depot: this line can hold one train. Unlock Signalling in Research, then place signals."), Cp->id), false, true); }
			continue;
		}
		if (Cp && Cp->stopped) { if (FWbLogLine* Lw = LogFind(FString::Printf(TEXT("train_%u"), Cp->id))) { if (!Lw->bDone && Lw->Text.Contains(TEXT("Unlock Signalling"))) { LogDone(Lw->Key, FString::Printf(TEXT("Signalling is unlocked for train %u's line"), Cp->id)); } } }
		// what the line has so far: a second platform at one of its stations, a passing loop (points away from the
		// stations' fans and the depots' spurs, two to a loop), and signals
		TArray<FIntRect> Boxes;
		FString Second;
		int32 Places = 0;
		FIntRect Box(INT32_MAX, INT32_MAX, INT32_MIN, INT32_MIN);
		for (const wbg::StationView& V : Views)
		{
			if (!Ln.Stations.Contains(V.id) || V.tiles.empty()) { continue; }
			const FIntRect R = StationBox(V);
			Boxes.Add(R);
			Box.Min.X = FMath::Min(Box.Min.X, R.Min.X); Box.Min.Y = FMath::Min(Box.Min.Y, R.Min.Y); Box.Max.X = FMath::Max(Box.Max.X, R.Max.X); Box.Max.Y = FMath::Max(Box.Max.Y, R.Max.Y);
			if (PlatformLines(V) >= 2) { ++Places; if (Second.IsEmpty()) { Second = Game->StationName(V.id); } }
		}
		int32 Points = 0;
		bool bSignals = false;
		if (Boxes.Num() > 0 && Box.Width() < 90 && Box.Height() < 90)
		{
			const FIntRect Bx(FMath::Max(0, Box.Min.X - 6), FMath::Max(0, Box.Min.Y - 6), FMath::Min(C.width(), Box.Max.X + 6), FMath::Min(C.height(), Box.Max.Y + 6));
			for (int32 Y = Bx.Min.Y; Y < Bx.Max.Y; ++Y)
			{
				for (int32 X = Bx.Min.X; X < Bx.Max.X; ++X)
				{
					const wbg::Tile T = C.tile(X, Y);
					const uint8 P = uint8(T.pieces & 0x3F);
					if (!P) { continue; }
					if (!bSignals) { bSignals = !C.signals_on(X, Y).empty(); }
					if (T.station || T.depot) { continue; }
					if (LogBits(P) < 2 || LogBits(LogEdgesOf(P)) != 3) { continue; }     // points: two pieces sharing an edge
					bool bNear = false;
					for (const FIntRect& R : Boxes) { bNear |= BoxDist(R, FIntPoint(X, Y)) <= 3; }
					for (int32 Dy = -2; Dy <= 2 && !bNear; ++Dy) { for (int32 Dx = -2; Dx <= 2 && !bNear; ++Dx) { const int32 Nx = X + Dx, Ny = Y + Dy; if (Nx >= 0 && Ny >= 0 && Nx < C.width() && Ny < C.height() && C.tile(Nx, Ny).depot) { bNear = true; } } }
					if (!bNear) { ++Points; }
				}
			}
		}
		const int32 Loops = (Points + 1) / 2;
		Places += Loops;
		// stuck: a train held in its depot eight seconds, or the core's hint that trains of this line wait for each other
		// (or one waits long); the place the hint asks for is where the line's click goes
		// (a train waiting its turn at a line with a place to pass is no fault: a long wait is 30 s of game time in its
		// depot; trains that wait for each other are the core's deadlock, 20 s of it)
		bool bStuck = false, bDeadlock = false, bP = false; FVector P;
		uint32 Waiter = 0;
		for (const wbg::TrainInfo* T : Ln.Trains) { const uint64* H = HeldTickV.Find(T->id); if (!T->stopped && H && C.tick() - *H >= 900) { bStuck = true; Waiter = T->id; } }
		for (const wbg::Hint& H : Hints)
		{
			bool bMine = false;
			for (uint32 Tr : H.trains) { for (const wbg::TrainInfo* T : Ln.Trains) { bMine |= T->id == Tr; } }
			if (!bMine || !(H.kind == 5 || H.kind == 0 || H.kind == 1)) { continue; }
			if (H.kind == 0) { bStuck = true; bDeadlock = true; }

		}
		// the place: where the helper can really build one (the hint's place first, then the line's track from its middle
		// out), tried without building (Core::test), once per change of the map
		if (Boxes.Num() >= 2)
		{
			FPassPlace& Pp = PassPlaceV.FindOrAdd(Id);
			if (Pp.Rev != C.revision())
			{
				Pp.Rev = C.revision(); Pp.bOk = false;
				// the track changed: a train's long wait counts again from now (a wait from before the new place is no sign
				// that the place fails)
				for (const wbg::TrainInfo* T : Ln.Trains) { if (uint64* H = HeldTickV.Find(T->id)) { *H = C.tick(); } }
				TArray<FIntPoint> Cand;
				for (const wbg::Hint& H : Hints) { if (H.has_fix) { for (uint32 Tr : H.trains) { for (const wbg::TrainInfo* T : Ln.Trains) { if (T->id == Tr) { Cand.AddUnique(FIntPoint(H.fix_x, H.fix_y)); } } } } }
				const FVector2D Mid((Boxes[0].Min.X + Boxes[0].Max.X + Boxes[1].Min.X + Boxes[1].Max.X) * 0.25, (Boxes[0].Min.Y + Boxes[0].Max.Y + Boxes[1].Min.Y + Boxes[1].Max.Y) * 0.25);
				TArray<FIntPoint> Track;
				const FIntRect Bx(FMath::Max(0, Box.Min.X - 4), FMath::Max(0, Box.Min.Y - 4), FMath::Min(C.width(), Box.Max.X + 4), FMath::Min(C.height(), Box.Max.Y + 4));
				for (int32 Y = Bx.Min.Y; Y < Bx.Max.Y && Bx.Width() < 90 && Bx.Height() < 90; ++Y)
				{
					for (int32 X = Bx.Min.X; X < Bx.Max.X; ++X)
					{
						const wbg::Tile T = C.tile(X, Y);
						if (LogBits(uint8(T.pieces & 0x3F)) == 1 && !T.station && !T.depot) { Track.Add(FIntPoint(X, Y)); }
					}
				}
				Track.Sort([&Mid](const FIntPoint& A, const FIntPoint& B) { return FVector2D::DistSquared(FVector2D(A.X + 0.5, A.Y + 0.5), Mid) < FVector2D::DistSquared(FVector2D(B.X + 0.5, B.Y + 0.5), Mid); });
				for (int32 k = 0; k < Track.Num() && Cand.Num() < 48; k += 2) { Cand.AddUnique(Track[k]); }
				for (const FIntPoint& Tp : Cand)
				{
					wbg::Cmd Cm; Cm.kind = wbg::CmdKind::PlaceSuggested; Cm.x = Tp.X; Cm.y = Tp.Y;
					if (C.test(Cm).ok) { Pp.Tile = Tp; Pp.bOk = true; break; }
				}
			}
			if (Pp.bOk) { bP = true; P = Wb::ToUE(Pp.Tile.X + 0.5, Pp.Tile.Y + 0.5, Game->GetLand() ? Game->GetLand()->SurfaceLevel(Pp.Tile.X + 0.5, Pp.Tile.Y + 0.5) : 0.0); }
		}
		// done: a place to pass with its signals, and every train of the line out and running a while, none stuck
		bool bAllRun = !bStuck;
		for (const wbg::TrainInfo* T : Ln.Trains) { bAllRun &= !T->stopped && !T->depot; }
		FWbLogLine* L = LogFind(Kp);
		if (bAllRun && Places >= 1 && bSignals)
		{
			const double& Since = PassRunSinceV.FindOrAdd(Id, Now);
			if (L && !L->bDone && Now - Since >= 15.0) { LogDone(Kp, FString::Printf(TEXT("Train %u runs: two trains share its line now"), Id)); }
			continue;
		}
		PassRunSinceV.Remove(Id);
		if (L && L->bDone && !bStuck) { continue; }     // done, and nothing has gone wrong since
		// the words: nothing to pass at yet; a place without signals; a place, Start; stuck: what it has, and more
		FString T;
		const FString Has = Places >= 2 ? FString::Printf(TEXT("%d places to pass"), Places) : (!Second.IsEmpty() ? FString::Printf(TEXT("a second platform at %s"), *Second) : FString(TEXT("a passing loop")));
		if (Places == 0) { T = FString::Printf(TEXT("Two trains on one line need a place to pass: build a passing loop or a second platform on the line of train %u"), Id); }
		else if (!bSignals) { T = FString::Printf(TEXT("The line of train %u has %s: place signals at it, so one train waits there while the other passes"), Id, *Has); }
		else if (Cp && Cp->stopped) { T = FString::Printf(TEXT("Start train %u: its line has a place to pass now"), Cp->id); }
		else if (bDeadlock) { T = FString::Printf(TEXT("The line of train %u has %s so far, but its trains wait for each other: add another place to pass further along the line"), Id, *Has); }
		else if (bStuck) { T = FString::Printf(TEXT("The line of train %u has %s so far, but train %u still waits in its depot: add another place to pass further along the line"), Id, *Has, Waiter); }
		else { T = FString::Printf(TEXT("The line of train %u has %s now"), Id, *Has); }     // its trains take turns there, or soon pass
		LogPut(Kp, T, true, false, bP ? &P : nullptr);
	}
}

void FWbChain::UpdateLooseEnd()
{
	// s3c-c (the newcomer, confusing 1: five tries for a U-turn between two stations, "Connect the two stations" all along):
	// while the line between the first two stations is being laid, one line says where the track does not join yet, and
	// its click goes there: a piece's end that meets nothing near them, or the station the track does not reach yet
	const FWbGuide& G = GuideFullV;
	const bool bStep = G.Step == FName(TEXT("lay_track")) && G.Rings.Num() >= 2 && G.Rings[0].Kind == FName(TEXT("station")) && G.Rings[1].Kind == FName(TEXT("station"));
	if (!bStep)
	{
		if (FWbLogLine* L = LogFind(TEXT("track_gap"))) { (void)L; LogV.RemoveAll([](const FWbLogLine& X) { return X.Key == TEXT("track_gap"); }); }
		LooseRevV = ~0ull;
		return;
	}
	const wbg::Core& C = Game->Core();
	if (LooseRevV != C.revision())
	{
		LooseRevV = C.revision();
		bLooseV = false;
		const wbg::StationView A = C.station_view(G.Rings[0].Id), B = C.station_view(G.Rings[1].Id);
		if (A.id && B.id && !A.tiles.empty() && !B.tiles.empty())
		{
			const FIntRect Ra = StationBox(A), Rb = StationBox(B);
			const FIntRect Bx(FMath::Max(0, FMath::Min(Ra.Min.X, Rb.Min.X) - 10), FMath::Max(0, FMath::Min(Ra.Min.Y, Rb.Min.Y) - 10), FMath::Min(C.width(), FMath::Max(Ra.Max.X, Rb.Max.X) + 10), FMath::Min(C.height(), FMath::Max(Ra.Max.Y, Rb.Max.Y) + 10));
			if (Bx.Width() < 100 && Bx.Height() < 100)
			{
				TMap<FIntPoint, uint8> Axis;
				for (const wbg::StationView& V : C.station_views()) { for (const wbg::PlatformView& Pv : V.tiles) { Axis.Add(FIntPoint(Pv.x, Pv.y), Pv.axis); } }
				bool bTrack = false, bLoose = false;
				int32 BestD = INT32_MAX; FIntPoint Best(-1, -1); bool bNearA = true;
				bool bReachA = false, bReachB = false;
				for (int32 Y = Bx.Min.Y; Y < Bx.Max.Y; ++Y)
				{
					for (int32 X = Bx.Min.X; X < Bx.Max.X; ++X)
					{
						const wbg::Tile T = C.tile(X, Y);
						const uint8 Pc = uint8(T.pieces & 0x3F);
						if (!Pc || T.station) { continue; }
						bTrack = true;
						const uint8 E = LogEdgesOf(Pc);
						for (int32 e = 0; e < 4; ++e)
						{
							if (!(E & (1 << e))) { continue; }
							const FIntPoint N = FIntPoint(X, Y) + GLogEdgeStep[e];
							bool bMeets = false;
							if (N.X >= 0 && N.Y >= 0 && N.X < C.width() && N.Y < C.height())
							{
								const wbg::Tile Tn = C.tile(N.X, N.Y);
								if (LogEdgesOf(uint8(Tn.pieces & 0x3F)) & (1 << (e ^ 1))) { bMeets = true; }
								if (const uint8* Ax = Axis.Find(N)) { if ((*Ax == 0) == (e < 2)) { bMeets = true; if (Tn.station == A.id) { bReachA = true; } if (Tn.station == B.id) { bReachB = true; } } }
								if (Tn.depot || Tn.bridge_head || Tn.tunnel_mouth) { bMeets = true; }
							}
							if (bMeets) { continue; }
							bLoose = true;
							const int32 Da = BoxDist(Ra, FIntPoint(X, Y)), Db = BoxDist(Rb, FIntPoint(X, Y));
							if (FMath::Min(Da, Db) < BestD) { BestD = FMath::Min(Da, Db); Best = FIntPoint(X, Y); bNearA = Da <= Db; }
						}
					}
				}
				const auto Ground = [this](double X, double Y) { return Wb::ToUE(X, Y, Game->GetLand() ? Game->GetLand()->SurfaceLevel(X, Y) : 0.0); };
				if (bLoose)
				{
					bLooseV = true;
					LooseTextV = FString::Printf(TEXT("The track does not join yet: a loose end near %s"), *Game->StationName(bNearA ? A.id : B.id));
					LoosePlaceV = Ground(Best.X + 0.5, Best.Y + 0.5);
				}
				else if (bTrack && (!bReachA || !bReachB))
				{
					const wbg::StationView& Not = !bReachA ? A : B;
					const FIntRect R = StationBox(Not);
					bLooseV = true;
					LooseTextV = FString::Printf(TEXT("The track does not reach %s yet"), *Game->StationName(Not.id));
					LoosePlaceV = Ground((R.Min.X + R.Max.X) * 0.5, (R.Min.Y + R.Max.Y) * 0.5);
				}
			}
		}
	}
	if (bLooseV) { LogPut(TEXT("track_gap"), LooseTextV, false, false, &LoosePlaceV); }
	else { LogV.RemoveAll([](const FWbLogLine& X) { return X.Key == TEXT("track_gap"); }); }
}

void FWbChain::UpdateDemandLog(double Now)
{
	// 3d (the notes of step 3d-demand, docs/rules/28-demand.md): the log learns the asks. A town's ask is a goal line that
	// turns done when it is met ("Lindach has its timber: 6 houses"); the first ask brings one line on how; a town that
	// stops growing waits in red until it is released; the stock owing is said while it owes. A click flies to the town.
	const wbg::Core& C = Game->Core();
	auto TownPlace = [this](uint32 Town, FVector& Out) { if (const FWbTown* T = this->Town(Town)) { Out = T->Anchor; return true; } return false; };
	auto TownName = [this](uint32 Town) { const FWbTown* T = this->Town(Town); return T ? T->Name : FString(TEXT("A town")); };
	auto GoodWord = [this](int32 G) { const FWbGood* Gg = Good(G); return Gg ? Gg->Name.ToLower() : FString(TEXT("goods")); };
	const bool bPrimed = bLogEventsPrimedV;
	bLogEventsPrimedV = true;
	for (const wbg::ChainEventInfo& E : C.chain_events(LogEventSeqV))
	{
		LogEventSeqV = FMath::Max<uint64>(LogEventSeqV, E.seq);
		if (E.kind == wbg::EvAskMet) { FWbAskMet& M = MetV.FindOrAdd(E.town); M.Good = E.good; M.Amount = E.amount; M.Gift = E.gift; M.Tick = E.tick; }
		if (!bPrimed) { continue; }     // a loaded game: nothing of before is told again (its open asks are below)
		FVector P; const bool bP = TownPlace(E.town, P);
		const FString Kt = FString::Printf(TEXT("ask_%u"), E.town);
		if (E.kind == wbg::EvAskMet)
		{
			if (!LogFind(Kt)) { LogPut(Kt, FString::Printf(TEXT("%s asks for %d %s"), *TownName(E.town), E.amount, *GoodWord(E.good)), true, false, bP ? &P : nullptr); }
			LogDone(Kt, FString::Printf(TEXT("%s has its %s: %d houses"), *TownName(E.town), *GoodWord(E.good), E.gift));
		}
		else if (E.kind == wbg::EvTownStalled)
		{
			LogPut(FString::Printf(TEXT("stall_%u"), E.town), FString::Printf(TEXT("%s has stopped growing: it waits for %s"), *TownName(E.town), *GoodWord(E.good)), false, true, bP ? &P : nullptr);
		}
		else if (E.kind == wbg::EvTownReleased)
		{
			LogDone(FString::Printf(TEXT("stall_%u"), E.town), FString::Printf(TEXT("%s grows again"), *TownName(E.town)));
		}
		else if (E.kind == wbg::EvTownHemmedIn)
		{
			// round two: plain, not red (nothing is owed by the player); what to do: give it land
			LogPut(FString::Printf(TEXT("hemmed_%u"), E.town), FString::Printf(TEXT("%s has no land left to build on: track or a station hems it in, so it asks for nothing more"), *TownName(E.town)), false, false, bP ? &P : nullptr);
		}
		else if (E.kind == wbg::EvTownFreed)
		{
			LogDone(FString::Printf(TEXT("hemmed_%u"), E.town), FString::Printf(TEXT("%s has land to build on again"), *TownName(E.town)));
		}
		else if (E.kind == wbg::EvStockPaid)
		{
			LogDone(FString::Printf(TEXT("owes_%d"), int32(E.good)), FString::Printf(TEXT("The stock owes no %s any more"), *GoodWord(E.good)));
		}
	}
	// a met ask's stamp lasts until the town's next ask opens (a game minute), and a little longer if it has none
	for (auto It = MetV.CreateIterator(); It; ++It)
	{
		const FWbAsk* A = AskOfTown(It.Key());
		if ((A && A->opened_tick > It.Value().Tick + 1) || C.tick() > It.Value().Tick + uint64(wbg::Core::ask_next_ticks()) * 3) { It.RemoveCurrent(); }
	}
	// every ask shown now: its goal line (the same key all along: the next ask of a town opens its line again)
	for (const FWbAsk& A : AsksV)
	{
		FVector P; const bool bP = TownPlace(A.town, P);
		const FString Kt = FString::Printf(TEXT("ask_%u"), A.town);
		const FString T = A.invitation
			? FString::Printf(TEXT("%s asks for %d %s: it has no station yet"), *TownName(A.town), A.amount, *GoodWord(A.good))
			: FString::Printf(TEXT("%s asks for %d %s"), *TownName(A.town), A.amount, *GoodWord(A.good));
		const FWbLogLine* L = LogFind(Kt);
		// a met ask's done line stays until the next one opens (its tick is newer than the met one)
		const FWbAskMet* M = MetOf(A.town);
		if (L && L->bDone && M && A.opened_tick <= M->Tick + 1) { continue; }
		if (!L || L->Text != T || L->bDone)
		{
			// a new ask of a town that had one: the old line goes, the new one comes in its place at the end
			if (L && L->bDone) { LogV.RemoveAll([&Kt](const FWbLogLine& X) { return X.Key == Kt; }); }
			LogPut(Kt, T, true, false, bP ? &P : nullptr);
		}
		// the first ask: one line on how (the TTD way: a station there, the town in a train's orders)
		if (!bAskToldV)
		{
			bAskToldV = true;
			LogPut(TEXT("f_ask"), FString::Printf(TEXT("Towns ask for goods and grow on them, and what a train brings them is paid from the stock: a station at %s, and a train with %s wagons that stops there"), *TownName(A.town), *GoodWord(A.good)), false, false, bP ? &P : nullptr);
		}
	}
	// the stock owing: said while it owes, with what it owes now
	for (const FWbStockChip& Sc : StockV)
	{
		const FString Ko = FString::Printf(TEXT("owes_%d"), Sc.Good);
		if (Sc.Owed > 0) { LogPut(Ko, FString::Printf(TEXT("Deliveries took the stock below nothing: it owes %lld %s. What the works make fills it first, and building waits"), (long long)Sc.Owed, *GoodWord(Sc.Good)), false, true); }
		else if (FWbLogLine* L = LogFind(Ko)) { if (!L->bDone) { LogDone(Ko, FString::Printf(TEXT("The stock owes no %s any more"), *GoodWord(Sc.Good))); } }
	}
}

uint32 FWbChain::JamCure(const TArray<uint32>& Trains, uint8& OutMode) const
{
	OutMode = 0;
	// s3d-b (the newcomer's jam, the notes of step 3d-newcomer blocking 1): the cure is tried on a copy of the game, run half
	// a minute; the first try after which none of the trains waits for another any more is the cure. s3d-c (the core's
	// round three: "to depot" head to head turns the train round itself when a depot lies behind it): first "to depot"
	// alone on each train (one act), then turn round and "to depot" (a train sent there already: turn round alone, a
	// second press would take its order back). 0: none frees them.
	if (!Game) { return 0; }
	const std::vector<uint8> Bytes = Game->Core().save();
	auto Freed = [&Trains](const wbg::Core& T)
	{
		for (const wbg::Hint& H : T.hints()) { if (H.kind != 0) { continue; } for (uint32 Tr : H.trains) { if (Trains.Contains(Tr)) { return false; } } }
		for (uint32 Y : Trains)
		{
			const FString W = UTF8_TO_TCHAR(T.wait_text(Y).c_str());
			for (uint32 Z : Trains) { if (Z != Y && W.Contains(FString::Printf(TEXT("Train %u "), Z))) { return false; } }
		}
		return true;
	};
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (uint32 X : Trains)
		{
			wbg::Core T;
			if (!T.load(Bytes)) { return 0; }
			const bool bHeads = T.train(X).status == wbg::TrainStatus::HeadingDepot;
			uint8 Mode = 0;
			if (Pass == 0)
			{
				if (bHeads) { continue; }
				wbg::Cmd Dep; Dep.kind = wbg::CmdKind::SendToDepot; Dep.id = X; if (!T.exec(Dep).ok) { continue; }
				Mode = 1;
			}
			else
			{
				wbg::Cmd Turn; Turn.kind = wbg::CmdKind::TurnRound; Turn.id = X;
				if (!T.exec(Turn).ok) { continue; }
				// half a second between the two presses, as a player's hands take: the core's head-to-head check
				// (round three) reads the trains' waits of the last tick, so a send in the turn's own tick still sees
				// the turned train face the other and picks the depot beyond it
				for (int32 k = 0; k < 15; ++k) { T.step(); }
				if (!bHeads) { wbg::Cmd Dep; Dep.kind = wbg::CmdKind::SendToDepot; Dep.id = X; if (!T.exec(Dep).ok) { continue; } }
				Mode = bHeads ? 3 : 2;
			}
			for (int32 k = 0; k < 900; ++k) { T.step(); }
			if (Freed(T)) { OutMode = Mode; return X; }
		}
	}
	return 0;
}

FString FWbChain::DepotRefusal(uint32 Train) const
{
	// s3d-c: the core refuses "to depot" with depot_beyond_train when the depot ahead lies beyond a train facing this one
	// and none lies behind: the other train is the one to send away (the jam's cure when it is known, else the train it
	// waits for)
	uint32 Other = 0;
	for (const TPair<FString, FJam>& Jp : JamsV) { if (Jp.Value.Trains.Contains(Train) && Jp.Value.Cure && Jp.Value.Cure != Train) { Other = Jp.Value.Cure; break; } }
	if (!Other && Game)
	{
		const FString W = UTF8_TO_TCHAR(Game->Core().wait_text(Train).c_str());
		int32 At = W.Find(TEXT("Train "));
		if (At != INDEX_NONE) { Other = uint32(FCString::Atoi(*W.Mid(At + 6))); }
	}
	if (Other) { return FString::Printf(TEXT("Train %u has no depot behind it, and train %u faces it on the way to its depot: send train %u to the depot"), Train, Other, Other); }
	return FString::Printf(TEXT("Train %u has no depot behind it, and a train faces it on the way to its depot: send the other train to the depot"), Train);
}

void FWbChain::UpdateJams(double Now)
{
	(void)Now;
	const wbg::Core& C = Game->Core();
	TSet<FString> Live;
	JamTextV.Reset();
	for (const wbg::Hint& H : C.hints())
	{
		if (H.kind != 0 || H.trains.size() < 2) { continue; }
		TArray<uint32> Trs;
		for (uint32 Tr : H.trains) { Trs.Add(Tr); }
		Trs.Sort();
		FString Key = TEXT("jam");
		for (uint32 Tr : Trs) { Key += FString::Printf(TEXT("_%u"), Tr); }
		Live.Add(Key);
		FJam& J = JamsV.FindOrAdd(Key);
		J.Trains = Trs; J.Tile = FIntPoint(H.x, H.y);
		// tried again when the map changes or one of the trains' states does (sent to a depot, turned, stopped)
		uint64 Key2 = C.revision() * 1000003ull;
		for (uint32 Tr : Trs) { const wbg::TrainInfo Ti = C.train(Tr); Key2 = Key2 * 31ull + uint64(Ti.status) * 7ull + (Ti.stopped ? 1ull : 0ull); }
		if (J.Rev != Key2) { J.Rev = Key2; J.Cure = JamCure(Trs, J.CureMode); }
		// the trains named: "Train 2 and train 3", "Trains 2, 3 and 5"
		FString Names;
		if (Trs.Num() == 2) { Names = FString::Printf(TEXT("Train %u and train %u"), Trs[0], Trs[1]); }
		else
		{
			Names = TEXT("Trains ");
			for (int32 i = 0; i < Trs.Num(); ++i)
			{
				if (i == 0) { Names += FString::Printf(TEXT("%u"), Trs[i]); }
				else if (i + 1 == Trs.Num()) { Names += FString::Printf(TEXT(" and %u"), Trs[i]); }
				else { Names += FString::Printf(TEXT(", %u"), Trs[i]); }
			}
		}
		FString Text;
		if (J.Cure && J.CureMode == 1) { Text = FString::Printf(TEXT("%s wait for each other on one track: send train %u to the depot. Then build a passing loop on that line"), *Names, J.Cure); }
		else if (J.Cure && J.CureMode == 3) { Text = FString::Printf(TEXT("%s wait for each other on one track: turn train %u round (it is on its way to the depot already). Then build a passing loop on that line"), *Names, J.Cure); }
		else if (J.Cure) { Text = FString::Printf(TEXT("%s wait for each other on one track: turn train %u round, then send it to the depot. Then build a passing loop on that line"), *Names, J.Cure); }
		else { Text = FString::Printf(TEXT("%s wait for each other on one track and none can go back to a depot: lay track to a depot behind one of them"), *Names); }
		for (uint32 Tr : Trs) { JamTextV.Add(Tr, Text); }
		const FVector P = Wb::ToUE(H.x + 0.5, H.y + 0.5, Game->GetLand() ? Game->GetLand()->SurfaceLevel(H.x + 0.5, H.y + 0.5) : 0.0);
		LogPut(Key, Text, false, true, &P);
	}
	// a jam gone: its line done, once
	for (auto It = JamsV.CreateIterator(); It; ++It)
	{
		if (Live.Contains(It.Key())) { continue; }
		const TArray<uint32>& Trs = It.Value().Trains;
		FString Names = Trs.Num() == 2 ? FString::Printf(TEXT("Train %u and train %u"), Trs[0], Trs[1]) : FString(TEXT("The trains"));
		LogDone(It.Key(), FString::Printf(TEXT("%s run again"), *Names));
		It.RemoveCurrent();
	}
}
