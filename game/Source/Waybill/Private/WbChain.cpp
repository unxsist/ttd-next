// Step 2a: the first chain's views and actions for the interface (WbChain.h, the notes of step 2a).
#include "WbChain.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTools.h"

namespace
{
	const TCHAR* const GoodIds[] = { TEXT("logs"), TEXT("timber"), TEXT("bricks") };
	const TCHAR* const GoodNames[] = { TEXT("Logs"), TEXT("Timber"), TEXT("Bricks") };
	FName GoodPicture(int32 G) { return G >= 0 && G < 3 ? FName(*FString::Printf(TEXT("good_%s"), GoodIds[G])) : FName(TEXT("good_none")); }

	const TCHAR* VehiclePictureName(uint8 Kind)
	{
		switch (Kind)
		{
		case 0: return TEXT("veh_tank_engine");
		case 1: return TEXT("veh_open_wagon");
		case 2: return TEXT("veh_coach");
		case 3: return TEXT("veh_tender_engine");
		case 4: return TEXT("veh_covered_van");
		case 5: return TEXT("veh_log_wagon");
		default: return TEXT("veh_open_wagon");
		}
	}
}

FWbChain::FWbChain(UWbGame* InGame) : Game(InGame)
{
	Reset();
}

void FWbChain::Reset()
{
	GoodsV.Reset();
	for (int32 I = 0; I < 3; ++I)
	{
		FWbGood G;
		G.Index = I; G.Id = GoodIds[I]; G.Picture = GoodPicture(I); G.Name = GoodNames[I];
		G.bRaw = I == 0; G.bInPlay = I < 2;
		GoodsV.Add(G);
	}
	WorksKindsV.Reset();
	{
		FWbWorksKind K;
		K.Index = 0; K.Id = TEXT("sawmill"); K.Picture = TEXT("works_sawmill"); K.Name = TEXT("Sawmill"); K.Size = FIntPoint(3, 2);
		K.Takes = { 0 }; K.Makes = { 1 };
		WorksKindsV.Add(K);
	}
	NodesV.Reset();
	auto AddNode = [this](const TCHAR* Id, const TCHAR* Name, FIntPoint Cell, TArray<FName> Opens, EWbNodeState State)
	{
		FWbNode N;
		N.Index = NodesV.Num(); N.Id = Id; N.Picture = FName(*FString::Printf(TEXT("node_%s"), Id)); N.Name = Name;
		N.Cell = Cell; N.Opens = MoveTemp(Opens); N.State = State;
		NodesV.Add(N);
		return N.Index;
	};
	auto Deed = [](EWbDeedKind K, int32 Good, int32 Need, const TCHAR* Text)
	{
		FWbDeed D; D.Kind = K; D.Good = Good; D.Need = Need; D.Text = Text;
		D.Picture = K == EWbDeedKind::Made || K == EWbDeedKind::Delivered ? GoodPicture(Good)
			: K == EWbDeedKind::TrainsRunning ? FName(TEXT("deed_trains")) : K == EWbDeedKind::TownsLinked ? FName(TEXT("deed_towns")) : FName(TEXT("deed_stations"));
		return D;
	};
	int32 N0 = AddNode(TEXT("signalling"), TEXT("Signalling"), FIntPoint(0, 0), { TEXT("tool_signal"), TEXT("sig_path") }, EWbNodeState::Ready);
	NodesV[N0].Deeds = { Deed(EWbDeedKind::Made, 1, 40, TEXT("timber made")), Deed(EWbDeedKind::TrainsRunning, -1, 2, TEXT("trains under way")) };
	int32 N1 = AddNode(TEXT("engine"), TEXT("A stronger engine"), FIntPoint(0, 1), { TEXT("veh_tender_engine") }, EWbNodeState::Ready);
	NodesV[N1].Deeds = { Deed(EWbDeedKind::Made, 1, 120, TEXT("timber made")), Deed(EWbDeedKind::TownsLinked, -1, 2, TEXT("towns linked")) };
	int32 N2 = AddNode(TEXT("bridges"), TEXT("Bridges and tunnels"), FIntPoint(0, 2), { TEXT("bridge_long"), TEXT("tool_tunnel") }, EWbNodeState::Ready);
	NodesV[N2].Deeds = { Deed(EWbDeedKind::Made, 1, 200, TEXT("timber made")), Deed(EWbDeedKind::Stations, -1, 3, TEXT("stations")) };
	int32 N3 = AddNode(TEXT("brick"), TEXT("Brick and stone"), FIntPoint(1, 0), { TEXT("good_bricks") }, EWbNodeState::Later);
	NodesV[N3].After = { N0, N1, N2 };
	int32 N4 = AddNode(TEXT("age2"), TEXT("The next age"), FIntPoint(2, 1), {}, EWbNodeState::Later);
	NodesV[N4].After = { N3 };
	SelectedV = -1;
	SitesV.Reset();
	StockV.Reset();
	NewsV.Reset();
	PreviewCostV = FWbCost();
	PulseV = NAME_None;
	FullLoadStandIn.Reset();
	bResearchOpen = false;
}

int64 FWbChain::StockOf(int32 Good) const
{
	for (const FWbStockChip& C : StockV) { if (C.Good == Good && !C.bLocked) { return C.Count; } }
	return 0;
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
	Fill();
	const double Now = FPlatformTime::Seconds();
	for (int32 I = NewsV.Num() - 1; I >= 0; --I)
	{
		FWbNews& N = NewsV[I];
		const double Age = Now - N.PostedAt;
		const double Keep = N.Kind == EWbNewsKind::Crash || N.Kind == EWbNewsKind::NodeOpened ? 60.0 : 30.0;
		N.Life = float(FMath::Clamp(1.0 - Age / Keep, 0.0, 1.0));
		if (N.Life <= 0.0f) { NewsV.RemoveAt(I); }
	}
}

void FWbChain::Fill()
{
	FillStandIn();
}

void FWbChain::FillStandIn()
{
	bStandIn = true;
	if (!Game) { return; }
	const wbg::Core& C = Game->Core();
	// the stock: a little timber to look at
	if (StockV.Num() == 0)
	{
		for (int32 I = 0; I < 2; ++I) { FWbStockChip S; S.Good = I; S.Picture = GoodPicture(I); S.Count = I == 1 ? 25 : 0; StockV.Add(S); }
		FWbStockChip L; L.Good = 2; L.Picture = GoodPicture(2); L.bLocked = true; L.LockedBy = TEXT("brick"); StockV.Add(L);
	}
	// a camp and a sawmill near the map's middle, and every station
	SitesV.Reset();
	const int32 Mx = C.width() / 2, My = C.height() / 2;
	auto Anchor = [this](const FIntRect& R)
	{
		const double Cx = (R.Min.X + R.Max.X) * 0.5, Cy = (R.Min.Y + R.Max.Y) * 0.5;
		const double Z = Game->GetLand() ? Game->GetLand()->SurfaceLevel(Cx, Cy) : 0.0;
		return Wb::ToUE(Cx, Cy, Z) + FVector(0, 0, 600.0);
	};
	{
		FWbSite S; S.Kind = EWbSiteKind::Camp; S.Id = 1; S.Picture = TEXT("site_camp"); S.Name = TEXT("Camp");
		S.Tiles = FIntRect(Mx - 6, My - 1, Mx - 4, My + 1); S.Anchor = Anchor(S.Tiles);
		FWbGoodCount G; G.Good = 0; G.Picture = GoodPicture(0); G.Count = 18; G.Cap = 60; S.Waiting.Add(G);
		SitesV.Add(S);
	}
	{
		FWbSite S; S.Kind = EWbSiteKind::Works; S.Id = 1; S.WorksKind = 0; S.Picture = TEXT("works_sawmill"); S.Name = TEXT("Sawmill");
		S.Tiles = FIntRect(Mx + 4, My - 1, Mx + 7, My + 1); S.Anchor = Anchor(S.Tiles); S.bWorking = true; S.Made = 25; S.bServed = true;
		FWbGoodCount G; G.Good = 0; G.Picture = GoodPicture(0); G.Count = 6; G.Cap = 60; S.Waiting.Add(G);
		SitesV.Add(S);
	}
	for (const wbg::StationView& V : C.station_views())
	{
		FWbSite S; S.Kind = EWbSiteKind::Station; S.Id = V.id; S.Picture = TEXT("station"); S.Name = UTF8_TO_TCHAR(V.name.c_str());
		S.Tiles = FIntRect(V.lo_x, V.lo_y, V.hi_x + 1, V.hi_y + 1); S.Anchor = Wb::ToUE(V.sign_x, V.sign_y, V.sign_z) + FVector(0, 0, 400.0);
		FWbGoodCount G; G.Good = 0; G.Picture = GoodPicture(0); G.Count = 12; G.Cap = 0; S.Waiting.Add(G);
		SitesV.Add(S);
	}
	// the selected node's progress (stand-in: what is on the map)
	int32 Running = 0;
	for (const wbg::TrainInfo& T : C.train_infos()) { Running += T.has_engine && !T.stopped && !T.depot ? 1 : 0; }
	const int32 Stations = int32(C.stations().size());
	for (FWbNode& N : NodesV)
	{
		if (N.State == EWbNodeState::Later) { continue; }
		float Sum = 0.0f;
		for (FWbDeed& D : N.Deeds)
		{
			if (D.Kind == EWbDeedKind::Made) { D.Have = N.State == EWbNodeState::Selected ? int32(FMath::Min<int64>(StockOf(1), D.Need)) : 0; }
			else if (D.Kind == EWbDeedKind::TrainsRunning) { D.Have = Running; }
			else if (D.Kind == EWbDeedKind::Stations) { D.Have = Stations; }
			D.bDone = D.Have >= D.Need;
			Sum += D.Need > 0 ? FMath::Min(1.0f, float(D.Have) / float(D.Need)) : 1.0f;
		}
		N.Progress = N.Deeds.Num() ? Sum / N.Deeds.Num() : 0.0f;
	}
	// the cost at the pointer: a bridge or signals cost timber (stand-in numbers)
	PreviewCostV = FWbCost();
	const FWbTools& T = Game->Tools();
	if (T.bHasPreview)
	{
		PreviewCostV.bValid = true;
		int32 Timber = 0;
		for (const wbg::Bridge& B : T.Preview.bridges_added) { Timber += 4 * (FMath::Abs(B.bx - B.ax) + FMath::Abs(B.by - B.ay) - 1); }
		Timber += 2 * int32(T.Preview.signals_added.size());
		if (Timber > 0 && !bSandbox)
		{
			PreviewCostV.bFree = false;
			FWbGoodCount G; G.Good = 1; G.Picture = GoodPicture(1); G.Count = Timber; G.Cap = int32(StockOf(1)); PreviewCostV.Needs.Add(G);
			if (G.Cap < Timber) { PreviewCostV.bAffordable = false; FWbGoodCount M = G; M.Count = Timber - G.Cap; PreviewCostV.Missing.Add(M); }
		}
	}
	// the pulse: no sawmill placed -> the Works tool
	PulseV = SelectedV < 0 ? FName(TEXT("research_open")) : FName(TEXT("tool_works"));
}

FWbTrainCargo FWbChain::TrainCargo(uint32 Train) const
{
	FWbTrainCargo Out;
	if (!Game) { return Out; }
	const wbg::TrainInfo I = Game->Core().train(Train);
	if (!I.id) { return Out; }
	Out.Train = Train;
	Out.State = I.standing ? EWbCargoState::Loading : EWbCargoState::Moving;
	Out.AtStation = I.standing ? I.status_station : 0;
	int32 Have = 0, Cap = 0;
	for (wbg::VehicleKind K : I.vehicles)
	{
		FWbVehicleLoad V;
		V.Kind = uint8(K); V.Picture = VehiclePictureName(uint8(K)); V.bEngine = wbg::is_engine(K);
		if (!V.bEngine) { V.Good = 0; V.GoodPicture = GoodPicture(0); V.Capacity = 10; V.Amount = 6; Have += 6; Cap += 10; }
		Out.Vehicles.Add(V);
	}
	if (Cap > 0) { FWbGoodCount G; G.Good = 0; G.Picture = GoodPicture(0); G.Count = Have; G.Cap = Cap; Out.Totals.Add(G); }
	return Out;
}

FWbOrderFlags FWbChain::OrderFlags(uint32 Train, int32 Index) const
{
	FWbOrderFlags F;
	if (!Game) { return F; }
	const std::vector<wbg::Order> O = Game->Core().orders(Train);
	if (Index < 0 || Index >= int32(O.size())) { return F; }
	F.bCanFullLoad = O[Index].kind == wbg::OrderKind::Station;
	F.bFullLoad = FullLoadStandIn.Contains(FIntPoint(int32(Train), Index));
	return F;
}

FWbCost FWbChain::VehicleCost(uint8 Kind) const
{
	FWbCost C;
	C.bValid = true;
	if (bSandbox) { return C; }
	if (Kind == uint8(wbg::VehicleKind::TenderEngine))
	{
		C.bFree = false;
		FWbGoodCount G; G.Good = 1; G.Picture = GoodPicture(1); G.Count = 60; G.Cap = int32(StockOf(1)); C.Needs.Add(G);
		if (G.Cap < G.Count) { C.bAffordable = false; FWbGoodCount M = G; M.Count = G.Count - G.Cap; C.Missing.Add(M); }
		const FWbLock L = Lock(TEXT("buy_3"));
		C.bLocked = L.bLocked; C.LockedBy = L.Node; C.LockedPicture = L.NodePicture;
	}
	return C;
}

FWbLock FWbChain::Lock(FName ActionId) const
{
	FWbLock L;
	if (bSandbox) { return L; }
	const FString S = ActionId.ToString();
	FName Node;
	if (S == TEXT("tool_signal") || S.StartsWith(TEXT("sig_kind_")) || S == TEXT("sig_suggest")) { Node = TEXT("signalling"); }
	else if (S == TEXT("buy_3") || S == TEXT("veh_tender_engine")) { Node = TEXT("engine"); }
	else if (S == TEXT("tool_tunnel") || S == TEXT("bridge_long")) { Node = TEXT("bridges"); }
	else if (S == TEXT("good_bricks")) { Node = TEXT("brick"); }
	if (Node.IsNone()) { return L; }
	for (const FWbNode& N : NodesV)
	{
		if (N.Id == Node) { L.bLocked = N.State != EWbNodeState::Open; L.Node = N.Id; L.NodePicture = N.Picture; }
	}
	return L;
}

void FWbChain::PostNews(EWbNewsKind Kind, FName Picture, const FString& Line, FIntPoint Tile, uint32 Train, uint32 Station)
{
	FWbNews N;
	N.Id = NextNewsId++; N.Kind = Kind; N.Picture = Picture; N.Line = Line; N.Tile = Tile; N.Train = Train; N.Station = Station;
	N.PostedAt = FPlatformTime::Seconds();
	NewsV.Insert(N, 0);
	if (NewsV.Num() > 8) { NewsV.SetNum(8); }
}

bool FWbChain::Action(const FString& Id)
{
	if (!Game) { return false; }
	if (Id == TEXT("research_open")) { bResearchOpen = !bResearchOpen; return true; }
	if (Id == TEXT("research_close")) { bResearchOpen = false; return true; }
	if (Id.StartsWith(TEXT("research_select_")))
	{
		const int32 I = FCString::Atoi(*Id.RightChop(16));
		if (NodesV.IsValidIndex(I) && (NodesV[I].State == EWbNodeState::Ready || NodesV[I].State == EWbNodeState::Selected))
		{
			for (FWbNode& N : NodesV) { if (N.State == EWbNodeState::Selected) { N.State = EWbNodeState::Ready; } }
			NodesV[I].State = EWbNodeState::Selected;
			SelectedV = I;
		}
		return true;
	}
	if (Id == TEXT("tool_works"))
	{
		FWbTools& T = Game->Tools();
		T.SetTool(T.GetTool() == EWbTool::Works && !T.IsRemove() ? EWbTool::None : EWbTool::Works);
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
			const FIntPoint K(int32(Game->PanelId), I);
			if (FullLoadStandIn.Contains(K)) { FullLoadStandIn.Remove(K); } else { FullLoadStandIn.Add(K); }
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
			if (E.Tile.X >= 0 && Game->GetRig()) { Game->GetRig()->Target().Focus.X = E.Tile.X * Wb::TileUU; Game->GetRig()->Target().Focus.Y = -E.Tile.Y * Wb::TileUU; }
			if (E.Train) { Game->OpenPanel(EWbPanel::Train, E.Train); }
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
	if (Id == TEXT("sandbox_on") || Id == TEXT("sandbox_off")) { bSandbox = Id == TEXT("sandbox_on"); return true; }
	return false;
}
