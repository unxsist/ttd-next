// Step 2a: the first chain's views and actions for the interface (WbChain.h, the notes of step 2a), read from the
// core through the facade (wbg::Core, core/include/wb/chain.h).
#include "WbChain.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTools.h"
#include "WbChainDraw.h"
#include "WbTune.h"
#include "Ui/WbUiCore.h"     // step 3: FWbUiPictures (a picture the atlas has)

#include <algorithm>

namespace
{
	// 2b: the goods' pictures by index, as the chain's goods table has them (the core's goods, then the ones the game
	// adds: stand-ins until the core has them, passengers, and the next age's first good shown locked in the strip).
	TArray<FName> GGoodPictures;
	FName GoodPicture(int32 G)
	{
		if (GGoodPictures.IsValidIndex(G)) { return GGoodPictures[G]; }
		const std::string K = G >= 0 && G < wbg::Core::good_count() ? wbg::Core::good_key(uint8(G)) : std::string();
		return K.empty() ? FName(TEXT("good_none")) : FName(*(FString(TEXT("good_")) + UTF8_TO_TCHAR(K.c_str())));
	}

	/** The side picture of a vehicle kind: "veh_<key>" from the core's model key (veh_tank_engine, veh_coal_wagon, ...). */
	FName VehiclePictureName(uint8 Kind)
	{
		static TArray<FName> Names;
		if (Names.Num() == 0)
		{
			Names.Init(FName(TEXT("veh_open_wagon")), int32(wbg::VehicleKind::Count));
			for (const wbg::VehicleModel& M : wbg::Core::vehicle_models())
			{
				FString Key = UTF8_TO_TCHAR(M.key.c_str());
				Key.RemoveFromStart(TEXT("vehicle_"));
				if (int32(M.kind) < Names.Num()) { Names[int32(M.kind)] = FName(*(FString(TEXT("veh_")) + Key)); }
			}
		}
		return Names.IsValidIndex(Kind) ? Names[Kind] : FName(TEXT("veh_open_wagon"));
	}

	/** What a core unlock opens (wb::Unlock), as pictures, and the control that wakes with the bar button it lives under. */
	struct FUnlockRow { const TCHAR* Pic0; const TCHAR* Pic1; const TCHAR* Control; const TCHAR* Button; };
	const FUnlockRow* UnlockRow(uint8 U)
	{
		static const FUnlockRow Rows[] = {
			{ TEXT("tool_signal"), TEXT("sig_path"), TEXT("tool_signal"), TEXT("tool_signal") },      // 0 signals
			{ TEXT("veh_tender_engine"), nullptr, TEXT("buy_3"), TEXT("trains") },                    // 1 the tender engine
			{ TEXT("bridge_long"), nullptr, TEXT("bridge_long"), TEXT("tool_bridge") },               // 2 long bridges
			{ TEXT("tool_tunnel"), nullptr, TEXT("tool_tunnel"), TEXT("tool_tunnel") },               // 3 tunnels
			{ TEXT("site_pit"), TEXT("good_coal"), nullptr, nullptr },                                // 4 the coal pits wake
			{ TEXT("veh_coal_wagon"), nullptr, TEXT("buy_6"), TEXT("trains") },                       // 5 the coal wagon
			{ TEXT("station_big"), nullptr, TEXT("station_big"), TEXT("tool_station") },              // 6 bigger stations
			{ TEXT("town_wants"), nullptr, nullptr, nullptr },                                        // 7 towns want timber and coal
			{ TEXT("site_mine"), nullptr, nullptr, nullptr },                                         // 8 the ore mines wake
			{ TEXT("works_ironworks"), TEXT("good_iron"), TEXT("works_kind_1"), TEXT("tool_works") }, // 9 the ironworks
			{ TEXT("veh_ore_wagon"), nullptr, TEXT("buy_7"), TEXT("trains") },                        // 10
			{ TEXT("veh_flat_wagon"), nullptr, TEXT("buy_8"), TEXT("trains") },                       // 11
			{ TEXT("veh_goods_engine"), nullptr, TEXT("buy_9"), TEXT("trains") },                     // 12
			{ TEXT("train_long"), nullptr, nullptr, nullptr },                                        // 13 longer trains
			{ TEXT("bridge_iron"), nullptr, TEXT("bridge_iron"), TEXT("tool_bridge") },               // 14 iron bridges
			{ TEXT("station_large"), nullptr, TEXT("station_large"), TEXT("tool_station") },          // 15 the largest stations
			{ TEXT("age_2"), nullptr, nullptr, nullptr },                                             // 16 the next age
			// step 3: the second age (core Unlock 17..30). Works kinds by their place in the Works tool (sawmill 0,
			// ironworks 1, brickworks 2, steelworks 3); vehicles by kind (buy_<kind>)
			{ TEXT("works_clay_pit"), TEXT("good_clay"), nullptr, nullptr },                          // 17 clay pits
			{ TEXT("works_brickworks"), TEXT("good_bricks"), TEXT("works_kind_2"), TEXT("tool_works") }, // 18 the brickworks
			{ TEXT("veh_clay_wagon"), nullptr, TEXT("buy_10"), TEXT("trains") },                      // 19 the clay wagon
			{ TEXT("veh_covered_van"), TEXT("good_bricks"), TEXT("buy_4"), TEXT("trains") },          // 20 bricks in the covered van
			{ TEXT("town_wants"), TEXT("good_bricks"), nullptr, nullptr },                            // 21 towns want bricks
			{ TEXT("works_steelworks"), TEXT("good_steel"), TEXT("works_kind_3"), TEXT("tool_works") }, // 22 the steelworks
			{ TEXT("veh_flat_wagon"), TEXT("good_iron"), TEXT("buy_8"), TEXT("trains") },             // 23 iron rides on
			{ TEXT("site_pit"), TEXT("good_coal"), nullptr, nullptr },                                // 24 deep pits
			{ TEXT("pic_viaduct"), nullptr, TEXT("bridge_kind_1"), TEXT("tool_bridge") },             // 25 the brick viaduct
			{ TEXT("veh_express_engine"), nullptr, TEXT("buy_11"), TEXT("trains") },                  // 26 the Lapwing
			{ TEXT("veh_heavy_engine"), nullptr, TEXT("buy_13"), TEXT("trains") },                    // 27 the Heron
			{ TEXT("veh_open_wagon"), TEXT("good_steel"), nullptr, nullptr },                         // 28 steel wagons
			{ TEXT("train_long"), nullptr, nullptr, nullptr },                                        // 29 trains of 22 wagons
			{ TEXT("age_3"), nullptr, nullptr, nullptr },                                             // 30 the third age
			{ TEXT("pic_works"), nullptr, TEXT("tool_works"), TEXT("tool_works") },                   // 31 Founding (s3b-game-c: the Works tool's own picture)
			// step 4a: the third age (core Unlock 32..44, rule 26 shifted by Founding)
			{ TEXT("works_oil_well"), TEXT("good_oil"), nullptr, nullptr },                           // 32 oil wells
			{ TEXT("works_refinery"), TEXT("good_diesel"), nullptr, nullptr },                        // 33 refineries
			{ TEXT("veh_tank_wagon"), nullptr, TEXT("buy_20"), TEXT("trains") },                      // 34 the tank wagon
			{ TEXT("veh_wagtail"), nullptr, TEXT("buy_15"), TEXT("trains") },                         // 35 the Wagtail
			{ TEXT("works_cement_works"), TEXT("good_cement"), nullptr, nullptr },                    // 36 the cement works wake
			{ TEXT("node_deep_wells"), TEXT("good_oil"), nullptr, nullptr },                          // 37 deep wells
			{ TEXT("town_wants"), TEXT("good_cement"), nullptr, nullptr },                            // 38 towns want cement
			{ TEXT("veh_cement_hopper"), nullptr, TEXT("buy_21"), TEXT("trains") },                   // 39 the cement hopper
			{ TEXT("veh_swift"), nullptr, TEXT("buy_16"), TEXT("trains") },                           // 40 the Swift
			{ TEXT("veh_godwit"), nullptr, TEXT("buy_18"), TEXT("trains") },                          // 41 the Godwit
			{ TEXT("pic_bridge_concrete"), nullptr, TEXT("bridge_kind_2"), TEXT("tool_bridge") },     // 42 the concrete viaduct
			{ TEXT("node_bogie_wagons"), nullptr, nullptr, nullptr },                                  // 43 bogie wagons
			{ TEXT("age_4"), nullptr, nullptr, nullptr } };                                           // 44 the fourth age
		return U < UE_ARRAY_COUNT(Rows) ? &Rows[U] : nullptr;
	}
	void UnlockPictures(uint8 U, TArray<FName>& Out)
	{
		if (const FUnlockRow* R = UnlockRow(U)) { Out.Add(R->Pic0); if (R->Pic1) { Out.Add(R->Pic1); } }
	}

	/** The core's unlock an action id stands for (-1: none; -2: a vehicle kind in OutKind). */
	int32 UnlockOf(const FString& S, uint8& OutKind)
	{
		if (S == TEXT("tool_signal") || S.StartsWith(TEXT("sig_kind_")) || S == TEXT("sig_suggest") || S == TEXT("sig_path")) { return 0; }
		if (S == TEXT("bridge_long")) { return 2; }
		if (S == TEXT("tool_tunnel")) { return 3; }
		if (S == TEXT("station_big")) { return 6; }     // 2b
		if (S == TEXT("town_wants")) { return 7; }
		if (S == TEXT("train_long")) { return 13; }
		if (S == TEXT("bridge_iron")) { return 14; }
		if (S == TEXT("station_large")) { return 15; }
		if (S == TEXT("veh_tender_engine")) { OutKind = 3; return -2; }
		if (S.StartsWith(TEXT("buy_"))) { OutKind = uint8(FCString::Atoi(*S.RightChop(4))); return -2; }
		return -1;
	}

	FWbGoodCount Count(int32 Good, int64 N, int64 Cap = 0)
	{
		FWbGoodCount G; G.Good = Good; G.Picture = GoodPicture(Good); G.Count = int32(N); G.Cap = int32(Cap);
		return G;
	}
}

FWbChain::FWbChain(UWbGame* InGame) : Game(InGame)
{
	Reset();
}

void FWbChain::Reset()
{
	LogV.Reset(); BasicsV = 0; BricksV = 0; bLogPrimedV = false; bResearchToldV = false; NodesOpenSeenV.Reset(); ResearchNewsV = 0; LostSinceV.Reset(); JamsV.Reset(); JamTextV.Reset(); JamAtV = 0.0; LogSettleAtV = 0.0; bLogSettledV = true; AsksV.Reset(); MetV.Reset(); AsksRevV = ~0ull; bDemandV = false; WagonLoadV.Reset(); LogEventSeqV = 0; bLogEventsPrimedV = false; bAskToldV = false; ClearSinceV.Reset(); HeldSinceV.Reset(); HeldTickV.Reset(); BriefSinceV.Reset(); LogReopenedV = 0; PassRunSinceV.Reset(); PassAtV = 0.0; PassPlaceV.Reset(); LooseRevV = ~0ull; bLooseV = false;     // s3c: the log
	TroublesV.Reset(); GuidedCopyV = 0; bFirstDone = false; bBrickDone = false; bSteelDone = false; FirstState.Reset();     // n5-first; step 3
	GoodsV.Reset();
	StockV.Reset();
	SitesV.Reset();
	NodesV.Reset();
	NewsV.Reset();
	WorksKindsV.Reset();
	PreviewCostV = FWbCost();
	PulseV = NAME_None;
	SelectedV = -1;
	bResearchOpen = false;
	EventSeq = 0;
	HintsSeen.Reset();
	bFilled = false;
	SeenStockRev = ~0ull;
	Plan.Reset();
	ResetAge();     // 2b
}

int64 FWbChain::StockOf(int32 Good) const
{
	for (const FWbStockChip& C : StockV) { if (C.Good == Good && !C.bLocked) { return C.Count; } }
	// a good the strip does not show (logs: counted, never spent) is still in the core's stock
	return Game && Good >= 0 && Good < wbg::Core::good_count() ? int64(Game->Core().stock(uint8(Good))) : 0;
}

const FWbSite* FWbChain::Site(EWbSiteKind Kind, uint32 Id) const
{
	for (const FWbSite& S : SitesV) { if (S.Kind == Kind && S.Id == Id) { return &S; } }
	return nullptr;
}

const FWbSite* FWbChain::SiteAt(int32 X, int32 Y) const
{
	for (const FWbSite& S : SitesV)
	{
		if (S.Kind == EWbSiteKind::Station) { if (Game && Game->Core().station_at(X, Y) == S.Id) { return &S; } continue; }
		if (X >= S.Tiles.Min.X && X < S.Tiles.Max.X && Y >= S.Tiles.Min.Y && Y < S.Tiles.Max.Y) { return &S; }
	}
	return nullptr;
}

void FWbChain::Tick(float Dt)
{
	// (measuring only: debug.chain_freeze 1 leaves the views as they were, to see what filling them costs a frame)
	const bool bFreeze = bFilled && FWbTune::Get().F(TEXT("debug.chain_freeze"), 0.0f) > 0.5f;
	if (!bFreeze)
	{
	Fill();
	FillAge(Dt);     // 2b: towns, fuel, passengers, goods on the move, the age, the guide
	}
	TickTurn(Dt);    // step 3: the turn of an age, as it plays (WbChainTurn.cpp)
	TickSaves(Dt);   // 2b: the autosave
	const double Now = FPlatformTime::Seconds();
	for (int32 I = NewsV.Num() - 1; I >= 0; --I)
	{
		FWbNews& N = NewsV[I];
		const double Keep = N.Kind == EWbNewsKind::Crash || N.Kind == EWbNewsKind::NodeOpened ? 60.0 : 30.0;
		N.Life = float(FMath::Clamp(1.0 - (Now - N.PostedAt) / Keep, 0.0, 1.0));
		// n5-first: a train that cannot do its job stays in the tray while the trouble lasts, and leaves when it is cured
		if (N.Kind == EWbNewsKind::TrainStuck) { const FWbTrainTrouble* T = TroublesV.Find(N.Train); N.Life = T && T->bShown && uint32(T->Kind) == N.Station ? 1.0f : 0.0f; }
		if (N.Life <= 0.0f) { NewsV.RemoveAt(I); }
	}
}

void FWbChain::Fill()
{
	if (!Game) { return; }
	const wbg::Core& C = Game->Core();
	const double Now = FPlatformTime::Seconds();
	bStandIn = false;
	bSandbox = C.sandbox();
	// ---- 3d: the asks (rule 28), read again when the core says anything on them changed ----
	bDemandV = C.demand_map();
	if (!bDemandV) { AsksV.Reset(); AsksRevV = ~0ull; }
	else if (C.demand_revision() != AsksRevV)
	{
		AsksRevV = C.demand_revision();
		AsksV.Reset();
		for (const wbg::AskInfo& A : C.asks())
		{
			FWbAsk X;
			X.town = A.town; X.cx = A.cx; X.cy = A.cy; X.good = A.good; X.amount = A.amount; X.come = A.come; X.gift = A.gift;
			X.invitation = A.invitation; X.waits = A.waits; X.number = A.number; X.opened_tick = A.opened_tick; X.hemmed_in = A.hemmed_in;
			for (uint32 Sx : A.stations) { X.stations.Add(Sx); }
			for (uint32 Tx : A.trains) { X.trains.Add(Tx); }
			AsksV.Add(MoveTemp(X));
		}
	}

	// ---- goods and the stock strip ----
	const std::vector<uint8> InPlay = C.goods_in_play();
	if (GoodsV.Num() == 0)
	{
		for (int32 I = 0; I < wbg::Core::good_count(); ++I)
		{
			FWbGood G;
			G.Index = I; G.Id = UTF8_TO_TCHAR(wbg::Core::good_key(uint8(I)).c_str()); G.Picture = GoodPicture(I);
			G.Name = UTF8_TO_TCHAR(wbg::Core::good_name(uint8(I)).c_str()); G.bRaw = wbg::Core::good_raw(uint8(I));
			GoodsV.Add(G);
		}
		// 2b: the age's goods the core does not have yet (stand-ins), passengers, and the next age's first good
		auto Has = [this](const TCHAR* Id) { for (const FWbGood& X : GoodsV) { if (X.Id == Id) { return true; } } return false; };
		auto Add = [this](const TCHAR* Id, const TCHAR* Name, bool bRawGood)
		{
			FWbGood B; B.Index = GoodsV.Num(); B.Id = Id; B.Picture = FName(*(FString(TEXT("good_")) + Id)); B.Name = Name; B.bRaw = bRawGood;
			GoodsV.Add(B);
		};
		bAgeStandIn = false;     // the core's age is in (n3-core, merged)
		if (!Has(TEXT("coal"))) { Add(TEXT("coal"), TEXT("Coal"), true); }
		if (!Has(TEXT("iron_ore"))) { Add(TEXT("iron_ore"), TEXT("Iron ore"), true); }
		if (!Has(TEXT("iron"))) { Add(TEXT("iron"), TEXT("Iron"), false); }
		if (!Has(TEXT("passengers"))) { Add(TEXT("passengers"), TEXT("Passengers"), false); }
		if (!Has(TEXT("bricks"))) { Add(TEXT("bricks"), TEXT("Bricks"), false); }     // (step 3: the core has bricks, clay and steel)
		GGoodPictures.Reset();
		for (FWbGood& X : GoodsV)
		{
			X.bStock = X.Id == TEXT("timber") || X.Id == TEXT("coal") || X.Id == TEXT("iron") || X.Id == TEXT("bricks") || X.Id == TEXT("steel");     // step 3: bricks and steel
			X.bFuel = X.Id == TEXT("coal") || X.Id == TEXT("diesel");     // step 4a: diesel, the second fuel (rule 27)
			X.bPeople = X.Id == TEXT("passengers");
			GGoodPictures.Add(X.Picture);
		}
		// where each good comes from and what carries it, from the core's tables (works kinds, vehicle models)
		for (uint8 K = 0; K < 16; ++K)
		{
			const wbg::WorksKindInfo Wk = wbg::Core::works_kind(K);
			if (Wk.key.empty()) { break; }
			const FString WkKey = UTF8_TO_TCHAR(Wk.key.c_str());
			const FName Pic = Wk.source ? (K == 2 ? FName(TEXT("site_pit")) : K == 3 ? FName(TEXT("site_mine")) : K == 5 ? FName(TEXT("works_clay_pit")) : FName(*(FString(TEXT("site_")) + WkKey))) : FName(*(FString(TEXT("works_")) + WkKey));     // 2b: site_camp, site_pit, site_mine; step 3: the clay pit's picture
			for (const wbg::GoodCount& M : Wk.makes)
			{
				if (!GoodsV.IsValidIndex(M.good)) { continue; }
				FWbGood& G = GoodsV[M.good];
				if (Wk.source) { G.SourcePicture = Pic; }
				else { G.MadeAtPicture = Pic; for (const wbg::GoodCount& T : Wk.takes) { G.MadeFrom.AddUnique(T.good); } }
			}
		}
		for (uint8 K = 0; K < uint8(FMath::Min(int32(wbg::VehicleKind::Count), wbg::Core::vehicle_kind_count())); ++K)
		{
			uint8 Gd = 0; int32 Cap = 0;
			if (!wbg::Core::vehicle_carries(wbg::VehicleKind(K), Gd, Cap) || !GoodsV.IsValidIndex(Gd)) { continue; }
			GoodsV[Gd].Wagons.Add(K);
			GoodsV[Gd].WagonPictures.Add(VehiclePictureName(K));
		}
		// step 3: the covered van carries bricks once the second age has begun (the core's static table has it carry
		// nothing: the first age's)
		const int32 Bricks = GoodsV.IndexOfByPredicate([](const FWbGood& X) { return X.Id == TEXT("bricks"); });
		if (Bricks >= 0 && !GoodsV[Bricks].Wagons.Contains(uint8(wbg::VehicleKind::CoveredVan))) { GoodsV[Bricks].Wagons.Add(uint8(wbg::VehicleKind::CoveredVan)); GoodsV[Bricks].WagonPictures.Add(VehiclePictureName(uint8(wbg::VehicleKind::CoveredVan))); }
	}
	for (FWbGood& G : GoodsV) { G.bInPlay = std::find(InPlay.begin(), InPlay.end(), uint8(G.Index)) != InPlay.end(); }
	const bool bAge = C.age_rules();
	{     // 2b: every frame (four chips): a good coming into play changes the strip without changing a count
		SeenStockRev = C.stock_revision();
		TArray<FWbStockChip> Old = StockV;
		StockV.Reset();
		// The strip shows what can be spent. In 2a everything is paid in timber; logs count in the core's stock when
		// loaded but pay for nothing, so their chip only ever grew (the playtest's finding 11: "money that cannot be
		// spent"). Where logs are is shown on the map's chips. chain.strip_unspent 1 shows every good in play again.
		const bool bShowUnspent = FWbTune::Get().F(TEXT("chain.strip_unspent"), 0.0f) > 0.5f;
		// 2b: the strip shows what can be spent: timber, coal, iron (the core's stock_strip: a good not in play yet is a
		// dimmed chip with its node's padlock, set below once the nodes are read), then the next age's first good, locked.
		auto Chip = [&](const FWbGood& Gd, uint32 LockedByNode, bool bLow, int64 Owed = 0)
		{
			FWbStockChip S; S.Good = Gd.Index; S.Picture = Gd.Picture; S.bFuel = Gd.bFuel; S.bLow = bLow; S.Owed = Owed;
			if (LockedByNode && !bSandbox) { S.bLocked = true; S.LockedBy = FName(*FString::Printf(TEXT("#%u"), LockedByNode)); StockV.Add(S); return; }
			S.Count = Gd.Index < wbg::Core::good_count() ? C.stock(uint8(Gd.Index)) : 0;
			for (const FWbStockChip& O : Old)
			{
				if (O.Good != Gd.Index || O.bLocked) { continue; }
				S.LastChange = O.LastChange; S.ChangedAt = O.ChangedAt;
				if (O.Count != S.Count) { S.LastChange = S.Count - O.Count; S.ChangedAt = Now; }
			}
			StockV.Add(S);
		};
		if (bAge) { for (const wbg::StripChipInfo& X : C.stock_strip()) { if (GoodsV.IsValidIndex(X.good)) { Chip(GoodsV[X.good], X.locked_by, X.low, X.owed); } } }
		else { for (const FWbGood& Gd : GoodsV) { if (Gd.bInPlay && (bShowUnspent || !Gd.bRaw)) { Chip(Gd, 0, false); } } }
		FWbStockChip L; L.Good = GoodIndex(TEXT("bricks")); L.Picture = GoodPicture(L.Good); L.bLocked = true; L.LockedBy = bAge ? TEXT("next_age") : TEXT("brick");
		StockV.Add(L);
	}

	// ---- research ----
	const std::vector<wbg::NodeInfo> Ns = C.research_nodes();
	const uint32 Sel = C.selected_node();
	if (NodesV.Num() != int32(Ns.size())) { NodesV.SetNum(int32(Ns.size())); }
	SelectedV = -1;
	for (int32 I = 0; I < int32(Ns.size()); ++I)
	{
		const wbg::NodeInfo& X = Ns[I];
		FWbNode& N = NodesV[I];
		const FString Key = UTF8_TO_TCHAR(X.key.c_str());
		N.Index = I; N.CoreId = X.id; N.Picture = Key == TEXT("node_founding") ? FName(TEXT("pic_works")) : FName(*Key);     // s3b-game-c: Founding has no picture of its own: the Works tool's N.Id = FName(*(Key.StartsWith(TEXT("node_")) ? Key.Mid(5) : Key));
		N.Name = UTF8_TO_TCHAR(X.name.c_str());
		const EWbNodeState Was = N.State;
		N.State = X.state == 3 ? EWbNodeState::Open : X.state == 2 ? EWbNodeState::Selected : X.state == 1 ? EWbNodeState::Ready : EWbNodeState::Later;
		if (N.State == EWbNodeState::Open && Was != EWbNodeState::Open) { N.OpenedAt = bFilled ? Now : -1e9; }
		N.Cell = FIntPoint(X.col, X.row);
		N.After.Reset();
		for (uint32 A : X.after) { for (int32 J = 0; J < int32(Ns.size()); ++J) { if (Ns[J].id == A) { N.After.Add(J); } } }
		N.Opens.Reset();
		N.Unlocks.Reset(); N.Buttons.Reset();
		for (uint8 U : X.opens)
		{
			UnlockPictures(U, N.Opens);
			if (const FUnlockRow* R = UnlockRow(U)) { if (R->Control) { N.Unlocks.Add(R->Control); N.Buttons.Add(R->Button); } }
		}
		N.Age = FMath::Max(0, int32(X.age) - 1); N.bGate = X.gate;     // 2b
		if (N.Id == TEXT("brick_stone") || N.Id == TEXT("brick")) { N.Opens.AddUnique(TEXT("good_bricks")); }
		N.Deeds.Reset();
		float Sum = 0.0f;
		for (const wbg::DeedInfo& D : X.deeds)
		{
			FWbDeed W;
			W.Have = int32(D.progress); W.Need = int32(D.target); W.bDone = D.done;
			const FString GoodKey = UTF8_TO_TCHAR(wbg::Core::good_key(D.good).c_str());
			switch (D.kind)
			{
			case 0:     // made; a raw good (coal) is "loaded"
				W.Kind = wbg::Core::good_raw(D.good) ? EWbDeedKind::Loaded : EWbDeedKind::Made;
				W.Good = D.good; W.Picture = GoodPicture(D.good); W.Text = GoodKey.Replace(TEXT("_"), TEXT(" ")) + (W.Kind == EWbDeedKind::Loaded ? TEXT(" loaded") : TEXT(" made"));
				break;
			case 1: W.Kind = EWbDeedKind::TrainsRunning; W.Picture = TEXT("deed_trains"); W.Text = TEXT("trains under way"); break;
			case 2: W.Kind = EWbDeedKind::TownsLinked; W.Picture = TEXT("deed_towns"); W.Text = TEXT("towns linked"); break;
			case 4: W.Kind = EWbDeedKind::TrainsOwned; W.Picture = TEXT("deed_trains"); W.Text = TEXT("trains"); break;
			case 5: W.Kind = EWbDeedKind::PassengersCarried; W.Picture = TEXT("deed_passengers"); W.Good = D.good; W.Text = TEXT("passengers carried"); break;
			case 6: W.Kind = EWbDeedKind::TownsServed; W.Picture = TEXT("deed_towns_served"); W.Text = TEXT("towns served"); break;
			case 7:
				W.Kind = EWbDeedKind::TownSize; W.Tier = D.tier;
				W.Picture = D.tier >= 3 ? TEXT("town_city") : D.tier == 2 ? TEXT("town_town") : D.tier == 1 ? TEXT("town_village") : TEXT("town_hamlet");
				W.Text = D.tier >= 3 ? TEXT("a city") : D.tier == 2 ? TEXT("a town") : D.tier == 1 ? TEXT("a village") : TEXT("a hamlet");
				break;
			case 8:
				W.Kind = EWbDeedKind::SourcesServed;
				W.Picture = D.works == 2 ? TEXT("site_pit") : D.works == 3 ? TEXT("site_mine") : D.works == 5 ? TEXT("works_clay_pit") : TEXT("site_camp");
				W.Text = D.works == 2 ? TEXT("coal pits served") : D.works == 3 ? TEXT("ore mines served") : D.works == 5 ? TEXT("clay pits served") : TEXT("camps served");     // step 3: clay pits
				{ const wbg::WorksKindInfo Wk = wbg::Core::works_kind(D.works); if (Wk.makes.size()) { W.Good = Wk.makes[0].good; } }
				break;
			case 9: W.Kind = EWbDeedKind::NodesOpen; W.Picture = TEXT("deed_nodes"); W.Text = TEXT("everything researched"); break;
			case 10: W.Kind = EWbDeedKind::CitiesServed; W.Picture = TEXT("deed_cities"); W.Text = TEXT("cities served"); break;     // step 3: served cities
			case 11: W.Kind = EWbDeedKind::AsksMet; W.Picture = TEXT("deed_asks_met"); W.Text = TEXT("asks met"); break;     // 3d: asks met since the age began
			default: W.Kind = EWbDeedKind::Stations; W.Picture = TEXT("deed_stations"); W.Text = TEXT("stations"); break;
			}
			if (W.Text.Len()) { W.Text[0] = FChar::ToUpper(W.Text[0]); }
			W.bSinceAge = D.since_age;     // step 3: counted since its age began (the hover says so)     // playtest 2a: the hover is a name ("Trains", "Timber made"), not a lowercase word
			Sum += W.Need > 0 ? FMath::Min(1.0f, float(W.Have) / float(W.Need)) : 1.0f;
			N.Deeds.Add(W);
		}
		N.Progress = N.State == EWbNodeState::Open ? 1.0f : N.Deeds.Num() ? Sum / N.Deeds.Num() : 0.0f;
		if (X.id == Sel) { SelectedV = I; }
	}
	// the strip's locked chips: their node by its id
	for (FWbStockChip& Sc : StockV)
	{
		const FString Lb = Sc.LockedBy.ToString();
		if (!Lb.StartsWith(TEXT("#"))) { continue; }
		const uint32 Want = uint32(FCString::Atoi(*Lb.Mid(1)));
		for (const FWbNode& N : NodesV) { if (N.CoreId == Want) { Sc.LockedBy = N.Id; } }
	}
	// the works kinds the Works tool places (2a: the sawmill; 2b on an age map: the ironworks too), locked or open
	{
		const std::vector<uint8> Placeable = C.placeable_works();
		int32 At = 0;
		for (uint8 Ck : wbg::Core::player_works())
		{
			if (Ck != 1 && !bAge && !bSandbox) { continue; }
			if ((Ck == 6 || Ck == 7) && C.age_number() < 2) { continue; }     // step 3: the second age's works only once it has begun (M11's tray unchanged)
			const wbg::WorksKindInfo K = wbg::Core::works_kind(Ck);
			if (!WorksKindsV.IsValidIndex(At)) { WorksKindsV.AddDefaulted(); }
			FWbWorksKind& W = WorksKindsV[At];
			W.Index = At; W.CoreKind = Ck; W.Id = UTF8_TO_TCHAR(K.key.c_str()); W.Picture = FName(*(FString(TEXT("works_")) + UTF8_TO_TCHAR(K.key.c_str()))); W.Name = UTF8_TO_TCHAR(K.name.c_str());
			W.Size = FIntPoint(FMath::Max<int32>(1, K.w), FMath::Max<int32>(1, K.h));
			W.Takes.Reset(); W.Makes.Reset();
			for (const wbg::GoodCount& G : K.takes) { W.Takes.Add(G.good); }
			for (const wbg::GoodCount& G : K.makes) { W.Makes.Add(G.good); }
			W.PerMinute = K.ticks_per_unit > 0 ? 1800.0f / K.ticks_per_unit : 0.0f;
			W.bLocked = !bSandbox && std::find(Placeable.begin(), Placeable.end(), Ck) == Placeable.end();
			W.LockedBy = NAME_None; W.LockedPicture = NAME_None;
			const uint32 By = W.bLocked ? C.works_locked_by(Ck) : 0;
			for (const FWbNode& N : NodesV) { if (By && N.CoreId == By) { W.LockedBy = N.Id; W.LockedPicture = N.Picture; } }
			++At;
		}
		WorksKindsV.SetNum(At);
		if (!WorksKindsV.IsValidIndex(WorksKind)) { WorksKind = 0; }
	}

	// ---- places: camps, works, stations ----
	SitesV.Reset();
	const std::vector<wbg::WorksInfo> Ws = C.works();
	auto Anchor = [this](const FIntRect& R, double Up)
	{
		const double Cx = (R.Min.X + R.Max.X) * 0.5, Cy = (R.Min.Y + R.Max.Y) * 0.5;
		const double Z = Game->GetLand() ? Game->GetLand()->SurfaceLevel(Cx, Cy) : 0.0;
		return Wb::ToUE(Cx, Cy, Z) + FVector(0, 0, Up);
	};
	for (const wbg::WorksInfo& W : Ws)
	{
		FWbSite S;
		// 2b: every source on the map is a "camp" to the 2a code (a camp, a coal pit, an ore mine); the works are the
		// sawmill and the ironworks
		const wbg::WorksKindInfo Kd = wbg::Core::works_kind(W.kind);
		const bool bCamp = Kd.source;
		S.Kind = bCamp ? EWbSiteKind::Source : EWbSiteKind::Works;
		S.Id = W.id; S.WorksKind = -1;
		for (const FWbWorksKind& Wk : WorksKindsV) { if (!bCamp && Wk.CoreKind == W.kind) { S.WorksKind = Wk.Index; } }
		S.Source = W.kind == 0 ? 0 : W.kind == 2 ? 1 : W.kind == 3 ? 2 : W.kind == 5 ? 3 /* step 3: a clay pit */ : -1;
		S.KindId = W.kind == 0 ? FName(TEXT("camp")) : W.kind == 2 ? FName(TEXT("pit")) : W.kind == 3 ? FName(TEXT("mine")) : FName(UTF8_TO_TCHAR(Kd.key.c_str()));
		S.KindAge = W.age; S.PlacedAge = W.placed_age;     // step 4a
		if (S.Source < 0 && bCamp && S.KindId == TEXT("oil_well")) { S.Source = 4; }     // step 4a: an oil well
		S.Picture = bCamp ? FName(*(FString(TEXT("site_")) + S.KindId.ToString())) : FName(*(FString(TEXT("works_")) + S.KindId.ToString()));
		// step 3: the clay pit's picture is the art's works_clay_pit (no site_ picture of its own)
		if (bCamp && !FWbUiPictures::Get().Has(S.Picture)) { const FName Wp(*(FString(TEXT("works_")) + S.KindId.ToString())); if (FWbUiPictures::Get().Has(Wp)) { S.Picture = Wp; } }
		S.Name = W.kind == 0 ? FString(TEXT("Camp")) : FString(UTF8_TO_TCHAR(Kd.name.c_str()));
		S.Tiles = FIntRect(W.x, W.y, W.x + W.w, W.y + W.h);
		S.Anchor = Anchor(S.Tiles, bCamp ? (W.kind == 2 ? 1500.0 : 900.0) : (W.kind == 4 || W.kind == 6 || W.kind == 7 || W.kind == 9 || W.kind == 10 ? 3200.0 : 2000.0));     // step 3: the brickworks' and steelworks' chimneys are tall
		const int32 Cap = Kd.pile_cap;
		const int32 InCap = W.kind == 1 ? FMath::Max(Cap, 60) : wbg::Core::input_pile_shown();
		for (const wbg::GoodCount& G : W.input) { S.Inputs.Add(Count(G.good, G.count, InCap)); }
		for (const wbg::GoodCount& G : W.output) { S.Outputs.Add(Count(G.good, G.count, Cap)); }
		if (bCamp) { S.Waiting = S.Outputs; }
		else
		{
			S.Waiting = S.Inputs;
			int64 Out = 0;
			for (const wbg::GoodCount& G : W.output) { Out += G.count; }
			S.Stack = Out <= 0 ? (W.made > 0 ? 1 : 0) : FMath::Clamp(int32(1 + 4 * Out / FMath::Max(1, Cap)), 1, 4);
		}
		// 2b: asleep until its node opens; what a standing works has none of; its rate
		S.bDormant = W.locked_by != 0 && !bSandbox;
		for (const FWbNode& N : NodesV) { if (S.bDormant && N.CoreId == W.locked_by) { S.LockedBy = N.Id; S.LockedPicture = N.Picture; } }
		if (S.bDormant) { S.Waiting.Reset(); }     // asleep: nothing to fetch (Outputs still says what its pile holds)
		for (uint8 G : W.lacks) { S.Lacks.Add(G); }
		S.PerMinute = float(W.per_minute);
		S.Pile = S.Waiting.Num() && S.Waiting[0].Cap > 0 ? (S.Waiting[0].Count <= 0 ? 0 : FMath::Clamp(FMath::RoundToInt(4.0f * S.Waiting[0].Count / S.Waiting[0].Cap), 1, 4)) : 0;
		S.bServed = !W.stations.empty();
		// ui-panels (2a round 3): the stall, what it makes and takes, its rate, where it sends
		{
			S.Stall = W.stall; S.SendsTo = W.sends_to;
			const wbg::WorksKindInfo K = wbg::Core::works_kind(W.kind);
			for (const wbg::GoodCount& G : K.makes) { S.Makes.Add(Count(G.good, G.count, 0)); }
			for (const wbg::GoodCount& G : K.takes) { S.Takes.Add(Count(G.good, G.count, 0)); }
			S.TicksPerUnit = K.ticks_per_unit;
		}
		S.bWorking = W.working && !S.bDormant;
		S.bQuiet = W.quiet; S.bOfMap = !W.founded && !bCamp && W.placed_age > 0;     // 3b
		S.Made = int32(W.made);
		// a camp faces its open side (+X of the model, its loading bank) towards the station it sends to; without one,
		// away from the wood (the side with the fewest trees beside it)
		const wbg::StationView Sv = bCamp && W.sends_to ? C.station_view(W.sends_to) : wbg::StationView();
		if (bCamp && Sv.id)
		{
			const double Dx = (Sv.lo_x + Sv.hi_x + 1) * 0.5 - (W.x + W.w * 0.5), Dy = (Sv.lo_y + Sv.hi_y + 1) * 0.5 - (W.y + W.h * 0.5);
			S.Turn = FMath::Abs(Dx) >= FMath::Abs(Dy) ? (Dx >= 0 ? 0 : 2) : (Dy >= 0 ? 1 : 3);
		}
		else if (bCamp)
		{
			int32 Best = MAX_int32;
			for (int32 Turn = 0; Turn < 4; ++Turn)
			{
				int32 Trees = 0;
				for (int32 k = -1; k <= W.w; ++k)
				{
					const FIntPoint P = Turn == 0 ? FIntPoint(W.x + W.w, W.y + k) : Turn == 1 ? FIntPoint(W.x + k, W.y + W.h) : Turn == 2 ? FIntPoint(W.x - 1, W.y + k) : FIntPoint(W.x + k, W.y - 1);
					if (P.X >= 0 && P.Y >= 0 && P.X < C.width() && P.Y < C.height()) { Trees += C.tile(P.X, P.Y).trees; }
				}
				if (Trees < Best) { Best = Trees; S.Turn = Turn; }
			}
		}
		else { S.Turn = W.rotated ? 1 : 0; }
		SitesV.Add(S);
	}
	// a station being placed lights the camps and works it would reach (their chips light up)
	if (Game->Tools().GetTool() == EWbTool::Station && !Game->Tools().IsRemove() && Game->GetChainDraw() && Game->GetChainDraw()->IsReachShown())
	{
		const FIntRect A = Game->GetChainDraw()->ReachArea;
		const std::vector<uint32> Lit = C.works_in_reach(A.Min.X, A.Min.Y, A.Max.X - 1, A.Max.Y - 1);
		for (FWbSite& S : SitesV) { S.bLit = std::find(Lit.begin(), Lit.end(), S.Id) != Lit.end(); }
	}
	const int32 FirstStation = SitesV.Num();
	for (const wbg::StationView& V : C.station_views())
	{
		FWbSite S;
		S.Kind = EWbSiteKind::Station; S.Id = V.id; S.Picture = TEXT("station"); S.Name = UTF8_TO_TCHAR(V.name.c_str());
		S.Tiles = FIntRect(V.lo_x, V.lo_y, V.hi_x + 1, V.hi_y + 1);
		S.Anchor = Wb::ToUE(V.sign_x, V.sign_y, V.sign_z) + FVector(0, 0, 700.0);
		const wbg::StationCargo G = C.station_goods(V.id);
		for (const wbg::GoodCount& X : G.waiting) { S.Waiting.Add(Count(X.good, X.count, 160)); }
		for (uint8 X : G.gives) { S.GivesGoods.AddUnique(X); }     // 2b
		for (uint8 X : G.takes) { S.TakesGoods.AddUnique(X); }
		S.bServed = !G.reaches.empty();
		S.Stall = G.stall;     // ui-panels (2a round 3)
		for (uint32 R : G.reaches) { for (int32 J = 0; J < FirstStation; ++J) { if (SitesV[J].Id == R) { S.Linked.Add(J); } } }
		SitesV.Add(S);
	}
	for (int32 J = 0; J < FirstStation; ++J)
	{
		for (const wbg::WorksInfo& W : Ws)
		{
			if (W.id != SitesV[J].Id) { continue; }
			for (uint32 St : W.stations) { for (int32 K = FirstStation; K < SitesV.Num(); ++K) { if (SitesV[K].Id == St) { SitesV[J].Linked.Add(K); } } }
		}
	}

	// ---- the cost at the pointer ----
	PreviewCostV = FWbCost();
	const FWbTools& T = Game->Tools();
	if (T.bHasPreview)
	{
		const wbg::Result& R = T.Preview;
		PreviewCostV.bValid = true;
		for (const wbg::GoodCount& G : R.cost) { if (G.count > 0) { PreviewCostV.Needs.Add(Count(G.good, G.count, C.stock(G.good))); } }
		for (const wbg::GoodShort& G : R.missing) { PreviewCostV.Missing.Add(Count(G.good, G.need - G.have)); }
		if (PreviewCostV.Needs.Num() == 0) { for (const wbg::GoodShort& G : R.missing) { PreviewCostV.Needs.Add(Count(G.good, G.need, G.have)); } }
		PreviewCostV.bFree = PreviewCostV.Needs.Num() == 0;
		PreviewCostV.bAffordable = PreviewCostV.Missing.Num() == 0;
		if (R.locked_by)
		{
			PreviewCostV.bLocked = true;
			for (const FWbNode& N : NodesV) { if (N.CoreId == R.locked_by) { PreviewCostV.LockedBy = N.Id; PreviewCostV.LockedPicture = N.Picture; } }
		}
	}

	// ---- news: the core's chain events, crashes and long waits ----
	for (const wbg::ChainEventInfo& E : C.chain_events(EventSeq))
	{
		EventSeq = FMath::Max<uint64>(EventSeq, E.seq);
		if (!bFilled) { continue; }
		const FString Good = UTF8_TO_TCHAR(wbg::Core::good_name(E.good).c_str());
		if (E.kind == 0) { PostNews(EWbNewsKind::FirstArrival, GoodPicture(E.good), FString::Printf(TEXT("First %s at %s"), *Good.ToLower(), *Game->StationName(E.station)), FIntPoint(E.x, E.y), E.train, E.station); }
		else if (E.kind == 1) { PostNews(EWbNewsKind::FirstMade, GoodPicture(E.good), FString::Printf(TEXT("The first %s is made"), *Good.ToLower()), FIntPoint(E.x, E.y)); }
		else if (E.kind == 2)
		{
			FName Pic = TEXT("node_signalling"); FString Name;
			for (const FWbNode& N : NodesV) { if (N.CoreId == E.node) { Pic = N.Picture; Name = N.Name; } }
			PostNews(EWbNewsKind::NodeOpened, Pic, FString::Printf(TEXT("%s researched"), *Name), FIntPoint(-1, -1));
		}
	}
	for (const wbg::Hint& H : C.hints())
	{
		// signals-2 (2b): a hint posted while signals were locked is posted once more when they open: its icon then
		// leads to the helper's answer (the top bit tells the two apart)
		const uint32 SeenKey = H.locked_by ? H.id : (H.id ^ 0x80000000u);
		if (HintsSeen.Contains(SeenKey)) { continue; }
		HintsSeen.Add(SeenKey);
		if (!bFilled) { continue; }
		const uint32 Tr = H.trains.size() ? H.trains[0] : 0;
		// while signals are locked the fix is the node that opens them: its picture on the icon
		FName NodePic;
		for (const FWbNode& N : NodesV) { if (H.locked_by && N.CoreId == H.locked_by) { NodePic = N.Picture; } }
		// a tray icon's hover is one short line (playtest 2a round 2: the held train's was a long sentence); the picture
		// says the rest, and a click goes there
		const FString Who = Tr ? FString::Printf(TEXT("Train %u"), Tr) : FString(TEXT("A train"));
		if (H.kind == 4) { PostNews(EWbNewsKind::Crash, TEXT("news_crash"), TEXT("Trains crashed"), FIntPoint(H.x, H.y), Tr); }
		else if (H.kind == 0) { PostNews(EWbNewsKind::TrainWaits, TEXT("veh_tank_engine"), TEXT("Trains block each other"), FIntPoint(H.x, H.y), Tr); }
		else if (H.kind == 1 || H.kind == 3) { PostNews(EWbNewsKind::TrainWaits, TEXT("veh_tank_engine"), Who + TEXT(" waits"), FIntPoint(H.x, H.y), Tr); }
		else if (H.kind == 5)
		{
			// s3c (M16: "Train 2 waits in the depot" and nothing more, three presses of Start): the reason and its cure
			const FString Why = Tr ? TrainWaitReason(Tr) : FString();
			PostNews(EWbNewsKind::DepotBlocked, NodePic.IsNone() ? FName(TEXT("depot")) : NodePic, Why.IsEmpty() ? Who + TEXT(" waits in the depot") : Why, FIntPoint(H.x, H.y), Tr);
		}
	}
	bFilled = true;
	FillPulse();
}

void FWbChain::FillPulse()
{
	// show, don't tell: the bar button the next step needs
	PulseV = NAME_None;
	if (bSandbox || !Game) { return; }
	const wbg::Core& C = Game->Core();
	if (SelectedV < 0) { bool bAny = false; for (const FWbNode& N : NodesV) { bAny |= N.State == EWbNodeState::Ready; } if (bAny) { PulseV = TEXT("research_open"); } return; }
	bool bCampServed = false, bWorks = false, bWorksServed = false;
	for (const FWbSite& S : SitesV)
	{
		if (S.Kind == EWbSiteKind::Camp) { bCampServed |= S.bServed; }
		if (S.Kind == EWbSiteKind::Works) { bWorks = true; bWorksServed |= S.bServed; }
	}
	if (!bCampServed) { PulseV = TEXT("tool_station"); return; }
	if (!bWorks) { PulseV = TEXT("tool_works"); return; }
	if (!bWorksServed) { PulseV = TEXT("tool_station"); return; }
	int32 Engines = 0;
	for (const wbg::TrainInfo& T : C.train_infos()) { Engines += T.has_engine ? 1 : 0; }
	// a train is bought in a depot's panel: once a depot stands, the depot itself is what to click (open_depot_<id>),
	// not the Depot tool (playtest finding 4)
	const std::vector<wbg::DepotView> Ds = C.depots();
	if (Ds.empty()) { PulseV = TEXT("tool_depot"); return; }
	const FName OpenDepot(*FString::Printf(TEXT("open_depot_%u"), Ds[0].id));
	if (Engines == 0) { PulseV = OpenDepot; return; }
	for (const FWbDeed& D : NodesV[SelectedV].Deeds)
	{
		if (D.bDone) { continue; }
		if (D.Kind == EWbDeedKind::TrainsRunning || D.Kind == EWbDeedKind::TrainsOwned) { PulseV = OpenDepot; return; }
		if (D.Kind == EWbDeedKind::Stations) { PulseV = TEXT("tool_station"); return; }
		if (D.Kind == EWbDeedKind::TownsLinked) { PulseV = TEXT("tool_track"); return; }
	}
}

FWbTrainCargo FWbChain::TrainCargo(uint32 Train) const
{
	FWbTrainCargo Out;
	if (!Game) { return Out; }
	const wbg::Core& C = Game->Core();
	const wbg::TrainInfo I = C.train(Train);
	if (!I.id) { return Out; }
	const wbg::TrainLoad L = C.train_cargo(Train);
	Out.Train = Train;
	Out.State = L.unloading ? EWbCargoState::Unloading : L.loading ? EWbCargoState::Loading : L.waiting_full_load ? EWbCargoState::WaitingFull : EWbCargoState::Moving;
	Out.AtStation = I.standing ? I.status_station : 0;
	TMap<int32, FIntPoint> Tot;
	for (const wbg::VehicleLoad& V : L.vehicles)
	{
		FWbVehicleLoad X;
		X.Kind = uint8(V.kind); X.Picture = VehiclePictureName(uint8(V.kind)); X.bEngine = wbg::is_engine(V.kind);
		if (V.carries) { X.Good = V.good; X.GoodPicture = GoodPicture(V.good); X.Amount = V.amount; X.Capacity = V.capacity; Tot.FindOrAdd(V.good) += FIntPoint(V.amount, V.capacity); }
		Out.Vehicles.Add(X);
	}
	for (const auto& KV : Tot) { Out.Totals.Add(Count(KV.Key, KV.Value.X, KV.Value.Y)); }
	Out.Stall = L.stall;     // ui-panels (2a round 3)
	// 2b: what it burns, whether it crawls, the people aboard
	const wbg::TrainFuelInfo Fu = C.train_fuel(Train);
	Out.bBurns = Fu.burns; Out.bCrawling = Fu.crawling || I.crawling;
	if (Fu.burns)
	{
		Out.FuelGood = Fu.good; Out.FuelPicture = GoodPicture(Fu.good); Out.BurnPer100Tiles = 0.0f;
		// by time (rule 18): what it burns a game minute while it is in steam, running or waiting, with its wagons now
		Out.BurnPerMinute = float(Fu.per_minute);
	}
	Out.CrawlFactor = Out.bCrawling ? wbg::Core::crawl_percent() / 100.0f : 1.0f;
	for (FWbVehicleLoad& X : Out.Vehicles)
	{
		if (X.Good >= 0 && wbg::Core::good_people(uint8(X.Good))) { X.bPeople = true; Out.Passengers += X.Amount; Out.PassengerCap += X.Capacity; }
	}
	if (Out.bCrawling) { Out.Stall = uint8(EWbStall::NoFuel); }
	static const TCHAR* StallPics[10] = { TEXT(""), TEXT("stall_no_station"), TEXT("stall_pile_full"), TEXT("stall_no_input"), TEXT("stall_reaches_nothing"), TEXT("stall_nothing_fits"),
		TEXT("stall_waits_turn"), TEXT("stall_dormant"), TEXT("stall_lacks_input"), TEXT("stall_no_fuel") };
	Out.StallPicture = Out.Stall < 10 ? FName(StallPics[Out.Stall]) : NAME_None;
	return Out;
}

FWbOrderFlags FWbChain::OrderFlags(uint32 Train, int32 Index) const
{
	FWbOrderFlags F;
	if (!Game) { return F; }
	const std::vector<wbg::Order> O = Game->Core().orders(Train);
	if (Index < 0 || Index >= int32(O.size())) { return F; }
	F.bCanFullLoad = O[Index].kind == wbg::OrderKind::Station;
	F.bFullLoad = O[Index].full_load;
	return F;
}

FWbCost FWbChain::VehicleCost(uint8 Kind) const
{
	FWbCost Out;
	Out.bValid = true;
	if (!Game) { return Out; }
	const wbg::Core& C = Game->Core();
	for (const wbg::GoodCount& G : C.vehicle_cost(wbg::VehicleKind(Kind)))
	{
		if (G.count <= 0) { continue; }
		const int64 Have = C.stock(G.good);
		Out.Needs.Add(Count(G.good, G.count, Have));
		if (Have < G.count) { Out.Missing.Add(Count(G.good, G.count - Have)); }
	}
	Out.bFree = Out.Needs.Num() == 0;
	Out.bAffordable = Out.Missing.Num() == 0;
	const FWbLock L = Lock(FName(*FString::Printf(TEXT("buy_%d"), Kind)));
	Out.bLocked = L.bLocked; Out.LockedBy = L.Node; Out.LockedPicture = L.NodePicture;
	return Out;
}

TArray<int32> FWbChain::CarriedBy(uint8 VehicleKind) const
{
	TArray<int32> Out;
	for (const FWbGood& G : GoodsV) { if (G.Wagons.Contains(VehicleKind)) { Out.Add(G.Index); } }
	return Out;
}

FWbLock FWbChain::Lock(FName ActionId) const
{
	FWbLock L;
	if (!Game || bSandbox) { return L; }
	const FString S = ActionId.ToString();
	uint8 Kind = 0;
	uint32 Node = 0;
	if (S == TEXT("good_bricks") && GoodsV.ContainsByPredicate([](const FWbGood& G) { return G.Id == TEXT("bricks") && G.bInPlay; })) { return L; }     // step 3: bricks are in play from the turn
	if (S == TEXT("bridge_kind_2")) { Node = Game->Core().bridge_kind_locked_by(2); if (!Node) { return L; } L.bLocked = true; for (const FWbNode& N : NodesV) { if (N.CoreId == Node) { L.Node = N.Id; L.NodePicture = N.Picture; } } return L; }     // step 4a: the concrete viaduct
	if (S == TEXT("bridge_kind_1")) { Node = Game->Core().bridge_kind_locked_by(1); if (!Node) { return L; } L.bLocked = true; for (const FWbNode& N : NodesV) { if (N.CoreId == Node) { L.Node = N.Id; L.NodePicture = N.Picture; } } return L; }     // step 3: the viaduct
	if (S == TEXT("good_bricks")) { L.bLocked = true; L.Node = TEXT("brick_stone"); L.NodePicture = TEXT("node_brick_stone"); for (const FWbNode& N : NodesV) { if (N.Id.ToString().StartsWith(TEXT("brick"))) { L.Node = N.Id; L.NodePicture = N.Picture; } } return L; }
	const int32 U = UnlockOf(S, Kind);
	if (U >= 0) { Node = Game->Core().locked_by(uint8(U)); }
	else if (U == -2) { Node = Game->Core().vehicle_locked_by(wbg::VehicleKind(Kind)); }
	else if (S == TEXT("tool_works")) { L.bLocked = WorksKindsV.Num() && WorksKindsV[0].bLocked; return L; }
	else if (S.StartsWith(TEXT("works_kind_")))     // 2b: the ironworks
	{
		const int32 K = FCString::Atoi(*S.RightChop(11));
		if (WorksKindsV.IsValidIndex(K) && WorksKindsV[K].bLocked) { L.bLocked = true; L.Node = WorksKindsV[K].LockedBy; L.NodePicture = WorksKindsV[K].LockedPicture; }
		return L;
	}
	else if (S.StartsWith(TEXT("veh_")))     // 2b: a vehicle by its picture name (veh_coal_wagon)
	{
		for (const FWbVehicleInfo& V : VehiclesV) { if (V.Picture == ActionId) { Node = Game->Core().vehicle_locked_by(wbg::VehicleKind(V.Kind)); } }
	}
	if (!Node) { return L; }
	L.bLocked = true;
	for (const FWbNode& N : NodesV) { if (N.CoreId == Node) { L.Node = N.Id; L.NodePicture = N.Picture; } }
	return L;
}

void FWbChain::PostNews(EWbNewsKind Kind, FName Picture, const FString& Line, FIntPoint Tile, uint32 Train, uint32 Station)
{
	FWbNews N;
	N.Id = NextNewsId++; N.Kind = Kind; N.Picture = Picture; N.Line = Line; N.Tile = Tile; N.Train = Train; N.Station = Station;
	N.PostedAt = FPlatformTime::Seconds();
	NewsV.Insert(N, 0);
	if (NewsV.Num() > 8) { NewsV.SetNum(8); }
	UE_LOG(LogWb, Display, TEXT("LogWb: news: %s"), *Line);
}

bool FWbChain::Action(const FString& Id)
{
	if (!Game) { return false; }
	if (ActionAge(Id) || ActionSave(Id)) { return true; }     // 2b: towns, sites, the age; saving
	if (ActionFirst(Id)) { return true; }     // n5-first: guide_go, ghost_build, cure_<train>
	if (Id == TEXT("research_open")) { bResearchOpen = !bResearchOpen; ResearchPageV = -1; return true; }
	if (Id == TEXT("research_close")) { bResearchOpen = false; return true; }
	// step 3: the tree's pages, one an age played
	if (Id == TEXT("research_page_prev")) { ResearchPageV = FMath::Max(0, ResearchPage() - 1); bResearchOpen = true; return true; }
	if (Id == TEXT("research_page_next")) { ResearchPageV = FMath::Min(AgeV, ResearchPage() + 1); bResearchOpen = true; return true; }
	if (Id.StartsWith(TEXT("research_page_"))) { ResearchPageV = FMath::Clamp(FCString::Atoi(*Id.RightChop(14)), 0, AgeV); bResearchOpen = true; return true; }
	if (Id.StartsWith(TEXT("research_select_")))
	{
		const int32 I = FCString::Atoi(*Id.RightChop(16));
		if (NodesV.IsValidIndex(I))
		{
			wbg::Cmd C; C.kind = wbg::CmdKind::SelectResearch; C.index = int32(NodesV[I].CoreId);
			const wbg::Result R = Game->PanelExec(C);
			Game->Tools().LastExec = R; Game->Tools().bLastExecOk = R.ok;
			Fill();
		}
		return true;
	}
	if (Id == TEXT("tool_works"))
	{
		FWbTools& T = Game->Tools();
		T.SetTool(T.GetTool() == EWbTool::Works && !T.IsRemove() ? EWbTool::None : EWbTool::Works);
		// step 3 round 2 (the newcomer's finding 1): the guide's works ghost is the target of its own tool: picking the
		// tool takes the ghost's kind (the tray's glowing tile need not be found first)
		if (T.GetTool() == EWbTool::Works && GuideV.bGhost && !GuideV.bQuiet)
		{
			for (const FWbWorksKind& K : WorksKindsV) { if (int32(K.CoreKind) == GuideV.GhostKind && !K.bLocked) { WorksKind = K.Index; } }
		}
		return true;
	}
	if (Id.StartsWith(TEXT("works_kind_")))
	{
		const int32 K = FCString::Atoi(*Id.RightChop(11));
		if (WorksKindsV.IsValidIndex(K)) { WorksKind = K; Game->Tools().SetTool(EWbTool::Works); }
		return true;
	}
	if (Id == TEXT("order_full_load") || Id.StartsWith(TEXT("order_full_load_")))
	{
		const int32 I = Id == TEXT("order_full_load") ? Game->SelOrder : FCString::Atoi(*Id.RightChop(16));
		if (Game->Panel == EWbPanel::Train && I >= 0)
		{
			wbg::Cmd C; C.kind = wbg::CmdKind::SetFullLoad; C.id = Game->PanelId; C.index = I; C.flag = !OrderFlags(Game->PanelId, I).bFullLoad;
			const wbg::Result R = Game->PanelExec(C);
			Game->Tools().LastExec = R; Game->Tools().bLastExecOk = R.ok;
		}
		return true;
	}
	if (Id.StartsWith(TEXT("news_go_")))
	{
		const uint32 N = uint32(FCString::Atoi(*Id.RightChop(8)));
		for (FWbNews& E : NewsV)
		{
			if (E.Id != N) { continue; }
			E.bNew = false;
			if (E.Kind == EWbNewsKind::TrainStuck) { const uint32 Tn = E.Train; ActionFirst(FString::Printf(TEXT("cure_%u"), Tn)); return true; }     // n5-first: to the cure
			if (E.Tile.X >= 0 && Game->GetRig()) { Game->GetRig()->Target().Focus.X = (E.Tile.X + 0.5) * Wb::TileUU; Game->GetRig()->Target().Focus.Y = -(E.Tile.Y + 0.5) * Wb::TileUU; }
			if (E.Train && Game->Core().train(E.Train).id) { Game->OpenPanel(EWbPanel::Train, E.Train); }
			if (E.Kind == EWbNewsKind::NodeOpened) { bResearchOpen = true; }
			// signals-2 (2b): a train that waits, or is held in its depot: the helper's answer for that place in hand (a
			// second platform, a passing loop, signals), the camera on it; a click on the map places it
			if ((E.Kind == EWbNewsKind::TrainWaits || E.Kind == EWbNewsKind::DepotBlocked) && E.Tile.X >= 0) { Game->Tools().SuggestAt(E.Tile); }
		}
		return true;
	}
	if (Id.StartsWith(TEXT("news_seen_")))
	{
		const uint32 N = uint32(FCString::Atoi(*Id.RightChop(10)));
		for (FWbNews& E : NewsV) { if (E.Id == N) { E.bNew = false; } }
		return true;
	}
	if (Id.StartsWith(TEXT("news_dismiss_")))
	{
		const uint32 N = uint32(FCString::Atoi(*Id.RightChop(13)));
		NewsV.RemoveAll([N](const FWbNews& E) { return E.Id == N; });
		return true;
	}
	if (Id == TEXT("sandbox_on") || Id == TEXT("sandbox_off"))
	{
		wbg::Cmd C; C.kind = wbg::CmdKind::SetSandbox; C.flag = Id == TEXT("sandbox_on");
		Game->Exec(C);
		Fill();
		return true;
	}
	return false;
}

int32 FWbChain::WagonLoad(int32 Good) const
{
	// 3d: the ticket draws one box per wagon-load: what one wagon of the good carries
	// (the wagons of the age being played: a later age's longer wagon would make the boxes wrong)
	const int32 Key = Good * 16 + AgeV;
	if (const int32* Have = WagonLoadV.Find(Key)) { return *Have; }
	int32 Cap = 0;
	if (Game)
	{
		for (int32 K = 0; K < wbg::Core::vehicle_kind_count(); ++K)
		{
			uint8 G = 0; wbg::i32 Ci = 0;
			if (Game->Core().vehicle_carries_now(wbg::VehicleKind(uint8(K)), G, Ci) && int32(G) == Good && Ci > Cap) { Cap = Ci; }
		}
	}
	if (Cap <= 0) { Cap = 20; }
	WagonLoadV.Add(Key, Cap);
	return Cap;
}
