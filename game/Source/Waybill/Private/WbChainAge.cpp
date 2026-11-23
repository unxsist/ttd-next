// Step 2b: the first age's views (WbChain.h, "2b"; the notes of step 2b-first-age, the notes of step 2b): towns, fuel
// and the crawl, passengers, goods on the move as events with a place, the age and its gate, what the life helpers
// read, the guide. Read from the core through the facade; where the core's age is not in yet the views hold stand-in
// data (IsAgeStandIn()).
#include "WbChain.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTools.h"
#include "WbTune.h"

#include <algorithm>
#include <initializer_list>

/** What the 2b fill remembers between frames. */
struct FWbAgeState
{
	bool bPrimed = false;                   // the first fill after a reset posts no events
	TMap<uint32, int64> Made;               // works -> units made
	TMap<uint64, int32> Aboard;             // train * 256 + good -> amount aboard
	TMap<int32, int64> StockWas;            // good -> the stock's count
	int32 ExecSeen = 0;
	TSet<uint32> CrawlWas;
	TMap<uint32, bool> WorkingWas;
	TMap<uint64, double> LoadingSince;      // train * 256 + good
	TMap<uint32, int32> HousesWas;          // town -> houses
	TMap<uint32, uint8> TierWas;
	TMap<uint32, double> GrewAt, TierAt;
	TArray<FWbSite> StandInSites;
	bool bStandInSites = false;
	FName StepWas;
	double StepSince = 0.0;
	uint64 StepStamp = 0;
	double Began = 0.0;                     // FPlatformTime::Seconds() of the reset
	TMap<int32, TArray<TPair<double, int32>>> Gains;    // good -> (when, how many) into the stock, the last minutes
	TMap<int32, TArray<TPair<double, int32>>> Burns;    // good -> burnt
	TSet<FName> NodeOpenWas;
};

class FWbAgeImpl
{
public:
	static FVector TileWorld(const UWbGame* G, double X, double Y, double Up = 0.0)
	{
		const double Z = G->GetLand() ? G->GetLand()->SurfaceLevel(X, Y) : 0.0;
		return Wb::ToUE(X, Y, Z) + FVector(0, 0, Up);
	}

	static FName GoodPic(const FWbChain& Ch, int32 Gi)
	{
		const FWbGood* Gd = Ch.Good(Gi);
		return Gd ? Gd->Picture : FName(TEXT("good_none"));
	}

	static const TCHAR* TierPicture(EWbTownTier T)
	{
		return T == EWbTownTier::City ? TEXT("town_city") : T == EWbTownTier::Town ? TEXT("town_town") : T == EWbTownTier::Village ? TEXT("town_village") : TEXT("town_hamlet");
	}
	static const TCHAR* TierName(EWbTownTier T)
	{
		return T == EWbTownTier::City ? TEXT("City") : T == EWbTownTier::Town ? TEXT("Town") : T == EWbTownTier::Village ? TEXT("Village") : TEXT("Hamlet");
	}
	static const TCHAR* StallPicture(EWbStall S)
	{
		switch (S)
		{
		case EWbStall::NoStation: return TEXT("stall_no_station");
		case EWbStall::PileFull: return TEXT("stall_pile_full");
		case EWbStall::NoInput: return TEXT("stall_no_input");
		case EWbStall::ReachesNothing: return TEXT("stall_reaches_nothing");
		case EWbStall::NothingFits: return TEXT("stall_nothing_fits");
		case EWbStall::WaitsTurn: return TEXT("stall_waits_turn");
		case EWbStall::Dormant: return TEXT("stall_dormant");
		case EWbStall::LacksInput: return TEXT("stall_lacks_input");
		case EWbStall::NoFuel: return TEXT("stall_no_fuel");
		default: return TEXT("");
		}
	}

	/** Stand-in sources until the core lays out its own: two coal pits and two ore mines on rocky land away from towns. */
	static void StandInSites(FWbChain& Ch, FWbAgeState& St)
	{
		if (St.bStandInSites) { return; }
		St.bStandInSites = true;
		St.StandInSites.Reset();
		const UWbGame* G = Ch.Game;
		const wbg::Core& C = G->Core();
		if (!C.world_camps() || C.sandbox()) { return; }     // a game map only (the older smokes' maps stay as they were)
		const std::vector<wbg::Town> Ts = C.towns();
		int32 Made = 0;
		for (int32 Y = 10; Y < C.height() - 10 && Made < 4; Y += 7)
		{
			for (int32 X = 10 + (Y * 5) % 9; X < C.width() - 10 && Made < 4; X += 23)
			{
				bool bFree = true;
				for (int32 Dy = 0; Dy < 2 && bFree; ++Dy)
				{
					for (int32 Dx = 0; Dx < 2 && bFree; ++Dx)
					{
						const wbg::Tile T = C.tile(X + Dx, Y + Dy);
						bFree = !T.water && !T.taken() && !T.pieces && !T.station && !T.depot && !T.works && !T.field;
					}
				}
				for (const wbg::Town& T : Ts) { if (FMath::Abs(T.cx - X) < 12 && FMath::Abs(T.cy - Y) < 12) { bFree = false; } }
				for (const FWbSite& O : St.StandInSites) { if (FMath::Abs(O.Tiles.Min.X - X) < 20 && FMath::Abs(O.Tiles.Min.Y - Y) < 20) { bFree = false; } }
				if (!bFree) { continue; }
				FWbSite S;
				const bool bPit = Made % 2 == 0;
				S.Kind = EWbSiteKind::Source; S.Id = 900000u + uint32(Made); S.Source = bPit ? 1 : 2;
				S.KindId = bPit ? TEXT("coal_pit") : TEXT("ore_mine");
				S.Picture = bPit ? TEXT("site_coal_pit") : TEXT("site_ore_mine");
				S.Name = bPit ? TEXT("Coal pit") : TEXT("Ore mine");
				S.Tiles = FIntRect(X, Y, X + 2, Y + 2);
				S.Anchor = TileWorld(G, X + 1.0, Y + 1.0, 900.0);
				S.bDormant = true; S.Stall = EWbStall::Dormant; S.StallPicture = StallPicture(S.Stall);
				S.LockedBy = bPit ? TEXT("coal") : TEXT("iron");
				S.LockedPicture = bPit ? TEXT("node_coal") : TEXT("node_iron");
				S.PerMinute = 20.0f;
				St.StandInSites.Add(S);
				++Made;
			}
		}
	}

	/** Stand-in nodes for the rest of the age (shown Later: they cannot be selected until the core has them). */
	static void StandInNodes(FWbChain& Ch, bool bShow)
	{
		TArray<FWbNode>& Ns = Ch.NodesV;
		for (int32 I = Ns.Num() - 1; I >= 0; --I) { if (Ns[I].State == EWbNodeState::Later) { Ns.RemoveAt(I); } }
		auto Deed = [&Ch](EWbDeedKind K, const TCHAR* Pic, const TCHAR* Text, int32 Need, const TCHAR* GoodId = nullptr, int32 Tier = -1)
		{
			FWbDeed D;
			D.Kind = K; D.Need = Need; D.Text = Text; D.Tier = Tier;
			D.Good = GoodId ? Ch.GoodIndex(GoodId) : -1;
			D.Picture = GoodId ? GoodPic(Ch, D.Good) : FName(Pic);
			return D;
		};
		auto Names = [](std::initializer_list<const TCHAR*> L) { TArray<FName> A; for (const TCHAR* X : L) { A.Add(FName(X)); } return A; };
		struct FRow { const TCHAR* Id; const TCHAR* Name; int32 Col, Row; };
		static const FRow Rows[] = {
			{ TEXT("coal"), TEXT("Coal"), 0, 1 }, { TEXT("passenger_service"), TEXT("Passenger service"), 1, 2 }, { TEXT("town_supplies"), TEXT("Town supplies"), 2, 2 },
			{ TEXT("iron"), TEXT("Iron"), 2, 0 }, { TEXT("goods_engine"), TEXT("A goods engine"), 3, 0 }, { TEXT("iron_bridges"), TEXT("Iron bridges and big stations"), 3, 1 },
			{ TEXT("next_age"), TEXT("The next age"), 4, 1 } };
		for (const FRow& R : Rows)
		{
			FWbNode N;
			N.Id = R.Id; N.Picture = FName(*(FString(TEXT("node_")) + R.Id)); N.Name = R.Name; N.Cell = FIntPoint(R.Col, R.Row);
			N.State = EWbNodeState::Later;
			const FString K = R.Id;
			if (K == TEXT("coal"))
			{
				N.Deeds.Add(Deed(EWbDeedKind::Made, nullptr, TEXT("Timber made"), 400, TEXT("timber")));
				N.Deeds.Add(Deed(EWbDeedKind::SourcesServed, TEXT("deed_sources"), TEXT("Camps served"), 2, TEXT("logs")));
				N.Opens = Names({ TEXT("site_coal_pit"), TEXT("veh_coal_wagon"), TEXT("good_coal") });
				N.Unlocks = Names({ TEXT("veh_coal_wagon") }); N.Buttons = Names({ TEXT("trains") });
				if (bShow) { N.State = EWbNodeState::Open; }
			}
			else if (K == TEXT("passenger_service"))
			{
				N.Deeds.Add(Deed(EWbDeedKind::PassengersCarried, TEXT("deed_passengers"), TEXT("Passengers carried"), 200));
				N.Deeds.Add(Deed(EWbDeedKind::TownSize, TEXT("deed_town_size"), TEXT("A village"), 600, nullptr, 1));
				N.Opens = Names({ TEXT("station_big") }); N.Unlocks = Names({ TEXT("station_big") }); N.Buttons = Names({ TEXT("tool_station") });
				if (bShow) { N.Deeds[0].Have = 120; N.Deeds[1].Have = 480; }
			}
			else if (K == TEXT("town_supplies"))
			{
				N.Deeds.Add(Deed(EWbDeedKind::PassengersCarried, TEXT("deed_passengers"), TEXT("Passengers carried"), 600));
				N.Deeds.Add(Deed(EWbDeedKind::TownsServed, TEXT("deed_towns_served"), TEXT("Towns served"), 2));
				N.Opens = Names({ TEXT("town_wants"), TEXT("good_timber"), TEXT("good_coal") });
			}
			else if (K == TEXT("iron"))
			{
				N.Deeds.Add(Deed(EWbDeedKind::Loaded, nullptr, TEXT("Coal loaded"), 500, TEXT("coal")));
				N.Deeds.Add(Deed(EWbDeedKind::TrainsOwned, TEXT("deed_trains"), TEXT("Trains"), 4));
				N.Opens = Names({ TEXT("site_ore_mine"), TEXT("works_ironworks"), TEXT("veh_ore_wagon"), TEXT("veh_flat_wagon"), TEXT("good_iron") });
				N.Unlocks = Names({ TEXT("works_kind_1") }); N.Buttons = Names({ TEXT("tool_works") });
			}
			else if (K == TEXT("goods_engine"))
			{
				N.Deeds.Add(Deed(EWbDeedKind::Made, nullptr, TEXT("Iron made"), 200, TEXT("iron")));
				N.Deeds.Add(Deed(EWbDeedKind::TownSize, TEXT("deed_town_size"), TEXT("A town"), 1200, nullptr, 2));
				N.Opens = Names({ TEXT("veh_goods_engine") }); N.Unlocks = Names({ TEXT("veh_goods_engine") }); N.Buttons = Names({ TEXT("trains") });
			}
			else if (K == TEXT("iron_bridges"))
			{
				N.Deeds.Add(Deed(EWbDeedKind::Made, nullptr, TEXT("Iron made"), 600, TEXT("iron")));
				N.Deeds.Add(Deed(EWbDeedKind::Stations, TEXT("deed_stations"), TEXT("Stations"), 5));
				N.Opens = Names({ TEXT("bridge_iron"), TEXT("station_large") });
			}
			else
			{
				N.bGate = true;
				N.Deeds.Add(Deed(EWbDeedKind::Made, nullptr, TEXT("Iron made"), 1500, TEXT("iron")));
				N.Deeds.Add(Deed(EWbDeedKind::TownSize, TEXT("deed_town_size"), TEXT("A city"), 3000, nullptr, 3));
				N.Deeds.Add(Deed(EWbDeedKind::NodesOpen, TEXT("deed_nodes"), TEXT("Everything researched"), 9));
				N.Opens = Names({ TEXT("age_2") });
			}
			float Sum = 0.0f;
			for (FWbDeed& D : N.Deeds) { D.bDone = D.Have >= D.Need; Sum += D.Need > 0 ? FMath::Min(1.0f, float(D.Have) / float(D.Need)) : 1.0f; }
			N.Progress = N.State == EWbNodeState::Open ? 1.0f : N.Deeds.Num() ? Sum / N.Deeds.Num() : 0.0f;
			Ns.Add(N);
		}
		// the three real nodes keep the core's cells in the first two columns
		for (int32 I = 0; I < Ns.Num(); ++I)
		{
			FWbNode& N = Ns[I];
			N.Index = I;
			if (N.Id == TEXT("signalling")) { N.Cell = FIntPoint(0, 0); N.Unlocks = Names({ TEXT("tool_signal") }); N.Buttons = Names({ TEXT("tool_signal") }); }
			else if (N.Id == TEXT("stronger_engine")) { N.Cell = FIntPoint(1, 0); N.Unlocks = Names({ TEXT("buy_3") }); N.Buttons = Names({ TEXT("trains") }); }
			else if (N.Id == TEXT("bridges_tunnels")) { N.Cell = FIntPoint(1, 1); N.Unlocks = Names({ TEXT("bridge_long"), TEXT("tool_tunnel") }); N.Buttons = Names({ TEXT("tool_bridge"), TEXT("tool_tunnel") }); }
		}
		auto Find = [&Ns](const TCHAR* Id) { for (int32 I = 0; I < Ns.Num(); ++I) { if (Ns[I].Id == Id) { return I; } } return -1; };
		auto After = [&](const TCHAR* Id, std::initializer_list<const TCHAR*> From) { const int32 I = Find(Id); if (I < 0) { return; } Ns[I].After.Reset(); for (const TCHAR* F : From) { const int32 J = Find(F); if (J >= 0) { Ns[I].After.Add(J); } } };
		After(TEXT("stronger_engine"), { TEXT("signalling"), TEXT("coal") });
		After(TEXT("bridges_tunnels"), { TEXT("signalling") });
		After(TEXT("passenger_service"), { TEXT("coal") });
		After(TEXT("town_supplies"), { TEXT("passenger_service") });
		After(TEXT("iron"), { TEXT("stronger_engine") });
		After(TEXT("goods_engine"), { TEXT("iron") });
		After(TEXT("iron_bridges"), { TEXT("iron"), TEXT("bridges_tunnels") });
		After(TEXT("next_age"), { TEXT("goods_engine"), TEXT("iron_bridges"), TEXT("town_supplies") });
	}
};

void FWbChain::ResetAge()
{
	AgeState = MakeShared<FWbAgeState>();
	AgeState->Began = FPlatformTime::Seconds();
	TownsV.Reset();
	VehiclesV.Reset();
	CrawlingV.Reset();
	AgesV.Reset();
	LoadingV.Reset();
	PlatformsV.Reset();
	GuideV = FWbGuide();
	OpenTownV = 0; OpenSiteV = 0;
	HoursV = 0.0;     // a loaded game sets its own after the load (WbSave.cpp)
	AgeV = 0; bAgeDone = false; bAgeEvent = false;
	// the events keep their sequence over a new map (a reader remembers the last it showed); the lists start empty
	GoodsEventsV.Reset();
	WorldEventsV.Reset();
}

int32 FWbChain::GoodIndex(FName Id) const
{
	for (const FWbGood& G : GoodsV) { if (G.Id == Id) { return G.Index; } }
	return -1;
}

const FWbTown* FWbChain::Town(uint32 Id) const
{
	for (const FWbTown& T : TownsV) { if (T.Id == Id) { return &T; } }
	return nullptr;
}

const FWbTown* FWbChain::TownAt(int32 X, int32 Y) const
{
	if (!Game || X < 0 || Y < 0 || X >= Game->Core().width() || Y >= Game->Core().height()) { return nullptr; }
	const wbg::Tile T = Game->Core().tile(X, Y);
	return T.town && (T.house || T.road) ? Town(T.town) : nullptr;
}

const FWbVehicleInfo* FWbChain::Vehicle(uint8 Kind) const
{
	for (const FWbVehicleInfo& V : VehiclesV) { if (V.Kind == Kind) { return &V; } }
	return nullptr;
}

const FWbPlatformPeople* FWbChain::PlatformPeople(uint32 Station) const
{
	for (const FWbPlatformPeople& P : PlatformsV) { if (P.Station == Station) { return &P; } }
	return nullptr;
}

void FWbChain::PostGoods(EWbGoodsEventKind Kind, int32 InGood, int32 Count, int32 InStock, FIntPoint Tile, const FVector& World, uint32 Train, uint32 Station, uint32 Works, uint32 InTown)
{
	if (Count <= 0) { return; }
	FWbGoodsEvent E;
	E.Seq = ++GoodsSeq; E.Kind = Kind; E.Good = InGood; E.Picture = FWbAgeImpl::GoodPic(*this, InGood); E.Count = Count; E.Stock = InStock;
	E.Tile = Tile; E.World = World; E.At = FPlatformTime::Seconds(); E.Train = Train; E.Station = Station; E.Works = Works; E.Town = InTown;
	GoodsEventsV.Add(E);
	if (GoodsEventsV.Num() > 96) { GoodsEventsV.RemoveAt(0, GoodsEventsV.Num() - 96); }
	UE_LOG(LogWb, Verbose, TEXT("LogWb: goods event %d: %d x %s at %d,%d (stock %+d)"), int32(Kind), Count, *E.Picture.ToString(), Tile.X, Tile.Y, InStock);
}

void FWbChain::PostWorld(EWbWorldEventKind Kind, uint32 Id, FName Picture, FIntPoint Tile, const FVector& World)
{
	FWbWorldEvent E;
	E.Seq = ++WorldSeq; E.Kind = Kind; E.Id = Id; E.Picture = Picture; E.Tile = Tile; E.World = World; E.At = FPlatformTime::Seconds();
	WorldEventsV.Add(E);
	if (WorldEventsV.Num() > 32) { WorldEventsV.RemoveAt(0, WorldEventsV.Num() - 32); }
	UE_LOG(LogWb, Display, TEXT("LogWb: world event %d id %u (%s) at %d,%d"), int32(Kind), Id, *Picture.ToString(), Tile.X, Tile.Y);
}

void FWbChain::FillAge(float Dt)
{
	if (!Game) { return; }
	if (!AgeState.IsValid()) { ResetAge(); }
	FWbAgeState& St = *AgeState;
	const wbg::Core& C = Game->Core();
	const double Now = FPlatformTime::Seconds();
	const bool bShow = bAgeStandIn && FWbTune::Get().F(TEXT("age.standin_show"), 0.0f) > 0.5f;
	const bool bGameMap = !bSandbox;

	// ---- stand-in: the rest of the age's nodes, the sources the core does not have yet ----
	if (bAgeStandIn)
	{
		FWbAgeImpl::StandInNodes(*this, bShow);
		FWbAgeImpl::StandInSites(*this, St);
		for (FWbSite S : St.StandInSites)
		{
			if (bShow && S.Source == 1) { S.bDormant = false; S.Stall = EWbStall::NoStation; S.StallPicture = FWbAgeImpl::StallPicture(S.Stall); S.Pile = 3; }
			const int32 G = GoodIndex(S.Source == 1 ? TEXT("coal") : TEXT("iron_ore"));
			FWbGoodCount Out; Out.Good = G; Out.Picture = FWbAgeImpl::GoodPic(*this, G); Out.Count = S.bDormant ? 0 : 45; Out.Cap = 60;
			S.Outputs.Add(Out); S.Waiting.Add(Out);
			SitesV.Add(S);
		}
	}

	// ---- every site: the 2b fields the 2a fill does not set ----
	for (FWbSite& S : SitesV)
	{
		if (S.Kind == EWbSiteKind::Station) { S.KindId = TEXT("station"); continue; }
		if (S.KindId.IsNone()) { S.KindId = S.Kind == EWbSiteKind::Works ? FName(TEXT("sawmill")) : FName(TEXT("camp")); }
		if (S.Kind == EWbSiteKind::Source && S.Source < 0) { S.Source = 0; }
		if (S.Kind == EWbSiteKind::Source && S.Outputs.Num() == 0) { S.Outputs = S.Waiting; }
		if (S.Kind == EWbSiteKind::Works && S.Inputs.Num() == 0) { S.Inputs = S.Waiting; }
		if (S.Kind == EWbSiteKind::Source && S.Outputs.Num() && S.Outputs[0].Cap > 0) { S.Pile = FMath::Clamp(int32(FMath::CeilToInt(4.0f * S.Outputs[0].Count / float(S.Outputs[0].Cap))), 0, 4); }
		if (S.Stall == EWbStall::None && !S.bDormant)
		{
			if (!S.bServed) { S.Stall = EWbStall::NoStation; }
			else if (S.Kind == EWbSiteKind::Works && !S.bWorking && S.Inputs.Num() && S.Inputs[0].Count == 0) { S.Stall = EWbStall::NoInput; }
			S.StallPicture = FWbAgeImpl::StallPicture(S.Stall);
		}
		if (S.PerMinute <= 0.0f) { S.PerMinute = S.Kind == EWbSiteKind::Works ? 90.0f : 20.0f; }
		if (bool* Was = St.WorkingWas.Find(S.Id))
		{
			if (*Was != S.bWorking && St.bPrimed && S.Kind == EWbSiteKind::Works) { PostWorld(S.bWorking ? EWbWorldEventKind::WorksStarted : EWbWorldEventKind::WorksStopped, S.Id, S.Picture, S.Tiles.Min, S.Anchor); }
			*Was = S.bWorking;
		}
		else
		{
			St.WorkingWas.Add(S.Id, S.bWorking);
			if (St.bPrimed && S.Kind == EWbSiteKind::Works) { PostWorld(EWbWorldEventKind::WorksPlaced, S.Id, S.Picture, S.Tiles.Min, S.Anchor); }
		}
	}

	// ---- vehicles ----
	if (VehiclesV.Num() == 0)
	{
		for (const wbg::VehicleModel& M : wbg::Core::vehicle_models())
		{
			FWbVehicleInfo V;
			V.Kind = uint8(M.kind); V.Id = UTF8_TO_TCHAR(M.key.c_str()); V.Name = UTF8_TO_TCHAR(M.name.c_str());
			V.Picture = FName(*(FString(TEXT("veh_")) + V.Id.ToString()));
			V.bEngine = M.engine; V.TopSpeedKmh = M.top_speed_kmh; V.PowerKw = M.power_kw;
			uint8 G = 0; int32 Cap = 0;
			if (!M.engine && wbg::Core::vehicle_carries(M.kind, G, Cap)) { V.Good = G; V.GoodPicture = FWbAgeImpl::GoodPic(*this, G); V.Capacity = Cap; }
			if (bAgeStandIn && M.kind == wbg::VehicleKind::TenderEngine) { V.bBurns = true; V.FuelGood = GoodIndex(TEXT("coal")); V.FuelPicture = TEXT("good_coal"); V.BurnPer100Tiles = 12.0f; }
			if (bAgeStandIn && M.kind == wbg::VehicleKind::Coach) { V.bPeople = true; V.Good = GoodIndex(TEXT("passengers")); V.GoodPicture = TEXT("good_passengers"); V.Capacity = 30; }
			VehiclesV.Add(V);
		}
		VehiclesV.StableSort([](const FWbVehicleInfo& A, const FWbVehicleInfo& B) { return A.bEngine && !B.bEngine; });
	}
	for (FWbVehicleInfo& V : VehiclesV)
	{
		const FWbLock L = Lock(FName(*FString::Printf(TEXT("buy_%d"), int32(V.Kind))));
		V.bLocked = L.bLocked; V.LockedBy = L.Node; V.LockedPicture = L.NodePicture;
	}

	// ---- goods on the move: what works made, what trains took on and set down ----
	TMap<int32, int32> Explained;     // good -> what the events below did to the stock
	for (const FWbSite& S : SitesV)
	{
		if (S.Kind != EWbSiteKind::Works) { continue; }
		int64& Was = St.Made.FindOrAdd(S.Id, int64(S.Made));
		const int32 D = int32(int64(S.Made) - Was);
		Was = S.Made;
		if (D <= 0 || !St.bPrimed) { continue; }
		int32 G = GoodIndex(TEXT("timber"));
		if (WorksKindsV.IsValidIndex(S.WorksKind) && WorksKindsV[S.WorksKind].Makes.Num()) { G = WorksKindsV[S.WorksKind].Makes[0]; }
		PostGoods(EWbGoodsEventKind::Made, G, D, D, FIntPoint((S.Tiles.Min.X + S.Tiles.Max.X) / 2, (S.Tiles.Min.Y + S.Tiles.Max.Y) / 2), S.Anchor, 0, 0, S.Id);
		Explained.FindOrAdd(G) += D;
	}
	LoadingV.Reset();
	CrawlingV.Reset();
	TSet<uint64> SeenAboard;
	const std::vector<wbg::TrainInfo> Infos = C.train_infos();
	for (const wbg::TrainInfo& I : Infos)
	{
		if (!I.has_engine) { continue; }
		const wbg::TrainLoad L = C.train_cargo(I.id);
		TMap<int32, int32> Tot;
		for (const wbg::VehicleLoad& V : L.vehicles) { if (V.carries) { Tot.FindOrAdd(V.good) += V.amount; } }
		const uint32 StationId = I.standing ? I.status_station : 0;
		const FWbSite* StSite = StationId ? Site(EWbSiteKind::Station, StationId) : nullptr;
		for (const auto& KV : Tot)
		{
			const uint64 Key = uint64(I.id) * 256ull + uint64(KV.Key);
			SeenAboard.Add(Key);
			int32* Was = St.Aboard.Find(Key);
			const int32 D = Was ? KV.Value - *Was : 0;
			if (Was) { *Was = KV.Value; } else { St.Aboard.Add(Key, KV.Value); }
			const FWbGood* Gd = Good(KV.Key);
			if (D != 0 && St.bPrimed && StSite)
			{
				const bool bCounts = Gd && Gd->bRaw && Gd->bStock;     // a raw stock good (coal) counts in the stock when loaded
				const FIntPoint Tile((StSite->Tiles.Min.X + StSite->Tiles.Max.X) / 2, (StSite->Tiles.Min.Y + StSite->Tiles.Max.Y) / 2);
				const bool bPeople = Gd && Gd->bPeople;
				if (D > 0) { PostGoods(bPeople ? EWbGoodsEventKind::Boarded : EWbGoodsEventKind::Loaded, KV.Key, D, bCounts ? D : 0, Tile, StSite->Anchor, I.id, StationId); if (bCounts) { Explained.FindOrAdd(KV.Key) += D; } }
				else { PostGoods(bPeople ? EWbGoodsEventKind::Alighted : EWbGoodsEventKind::Unloaded, KV.Key, -D, 0, Tile, StSite->Anchor, I.id, StationId); }
			}
			// what the crane and the men at the loading bank read
			if (StSite && (L.loading || L.unloading) && (D != 0 || St.LoadingSince.Contains(Key)))
			{
				FWbLoadingAt A;
				A.Train = I.id; A.Station = StationId; A.Good = KV.Key; A.bLoading = L.loading && !L.unloading;
				A.Since = St.LoadingSince.FindOrAdd(Key, Now);
				double Best = 1e18;
				for (int32 J : StSite->Linked)
				{
					if (!SitesV.IsValidIndex(J)) { continue; }
					const FWbSite& W = SitesV[J];
					bool bFits = false;
					for (const FWbGoodCount& X : (A.bLoading ? W.Outputs : W.Inputs)) { bFits |= X.Good == KV.Key; }
					if (!bFits) { continue; }
					A.Site = J;
					const FVector2D Wc((W.Tiles.Min.X + W.Tiles.Max.X) * 0.5, (W.Tiles.Min.Y + W.Tiles.Max.Y) * 0.5);
					for (const wbg::PlatformView& P : C.station_view(StationId).tiles)
					{
						const double Dd = FVector2D::DistSquared(Wc, FVector2D(P.x + 0.5, P.y + 0.5));
						if (Dd < Best) { Best = Dd; A.Tile = FIntPoint(P.x, P.y); }
					}
				}
				if (A.Tile.X < 0) { A.Tile = FIntPoint((StSite->Tiles.Min.X + StSite->Tiles.Max.X) / 2, (StSite->Tiles.Min.Y + StSite->Tiles.Max.Y) / 2); }
				A.World = FWbAgeImpl::TileWorld(Game, A.Tile.X + 0.5, A.Tile.Y + 0.5);
				A.WagonTile = A.Tile;
				LoadingV.Add(A);
			}
			else { St.LoadingSince.Remove(Key); }
		}
		// stand-in: with age.standin_show every train with a tender engine crawls
		if (bAgeStandIn && bShow) { for (wbg::VehicleKind K : I.vehicles) { if (K == wbg::VehicleKind::TenderEngine && !I.depot) { CrawlingV.Add(I.id); } } }
	}
	for (auto It = St.Aboard.CreateIterator(); It; ++It) { if (!SeenAboard.Contains(It.Key())) { It.RemoveCurrent(); } }
	for (uint32 T : CrawlingV) { if (!St.CrawlWas.Contains(T) && St.bPrimed) { PostWorld(EWbWorldEventKind::CrawlBegan, T, TEXT("stall_no_fuel"), FIntPoint(-1, -1), FVector::ZeroVector); } }
	for (uint32 T : St.CrawlWas) { if (!CrawlingV.Contains(T) && St.bPrimed) { PostWorld(EWbWorldEventKind::CrawlEnded, T, TEXT("good_coal"), FIntPoint(-1, -1), FVector::ZeroVector); } }
	St.CrawlWas = CrawlingV;

	// ---- the stock: what the events above do not explain was spent (a build), given back (undo) or burnt (fuel) ----
	const FWbTools& Tl = Game->Tools();
	const bool bExec = Tl.ExecCount != St.ExecSeen;
	St.ExecSeen = Tl.ExecCount;
	for (const FWbGood& Gd : GoodsV)
	{
		if (Gd.Index >= wbg::Core::good_count()) { continue; }
		const int64 Have = C.stock(uint8(Gd.Index));
		int64* Was = St.StockWas.Find(Gd.Index);
		const int64 D = Was ? Have - *Was : 0;
		if (Was) { *Was = Have; } else { St.StockWas.Add(Gd.Index, Have); }
		if (!St.bPrimed || !Gd.bStock) { continue; }
		const int32 Rest = int32(D) - Explained.FindRef(Gd.Index);
		const FIntPoint Tile = Tl.HoverTile.X >= 0 ? Tl.HoverTile : FIntPoint(-1, -1);
		const FVector Where = Tl.HoverTile.X >= 0 ? FWbAgeImpl::TileWorld(Game, Tl.HoverTile.X + 0.5, Tl.HoverTile.Y + 0.5, 200.0) : (Game->GetRig() ? Game->GetRig()->Target().Focus : FVector::ZeroVector);
		if (Rest < 0 && (bExec || !Gd.bFuel)) { PostGoods(EWbGoodsEventKind::Spent, Gd.Index, -Rest, Rest, Tile, Where); }
		else if (Rest < 0) { St.Burns.FindOrAdd(Gd.Index).Add(TPair<double, int32>(Now, -Rest)); }     // fuel: the core's own events place it (stage 1)
		else if (Rest > 0) { PostGoods(EWbGoodsEventKind::Refund, Gd.Index, Rest, Rest, Tile, Where); }
		if (D > 0) { St.Gains.FindOrAdd(Gd.Index).Add(TPair<double, int32>(Now, int32(D))); }
	}
	// the strip's 2b fields
	for (FWbStockChip& Chip : StockV)
	{
		const FWbGood* Gd = Good(Chip.Good);
		Chip.bFuel = Gd && Gd->bFuel;
		auto PerMinute = [Now](TArray<TPair<double, int32>>* Arr)
		{
			if (!Arr) { return 0.0f; }
			Arr->RemoveAll([Now](const TPair<double, int32>& P) { return Now - P.Key > 120.0; });
			int32 Sum = 0;
			for (const TPair<double, int32>& P : *Arr) { Sum += P.Value; }
			return Sum / 2.0f;
		};
		Chip.MadePerMinute = PerMinute(St.Gains.Find(Chip.Good));
		Chip.BurnPerMinute = PerMinute(St.Burns.Find(Chip.Good));
		if (bShow && Chip.bFuel && !Chip.bLocked) { Chip.BurnPerMinute = 14.0f; Chip.Count = 0; }
		const float Net = Chip.BurnPerMinute - Chip.MadePerMinute;
		Chip.MinutesLeft = Net > 0.01f ? float(Chip.Count) / Net : -1.0f;
		Chip.bEmpty = Chip.bFuel && !Chip.bLocked && Chip.Count <= 0 && (Chip.BurnPerMinute > 0.0f || CrawlingV.Num() > 0);
		Chip.bLow = Chip.bFuel && !Chip.bLocked && (Chip.bEmpty || (Chip.MinutesLeft >= 0.0f && Chip.MinutesLeft < 3.0f));
	}

	// ---- towns ----
	{
		const std::vector<wbg::Town> Ts = C.towns();
		TArray<FWbTown> Old = MoveTemp(TownsV);
		TownsV.Reset();
		const int32 Reach = wbg::Core::reach();
		int32 Largest = -1;
		for (const wbg::Town& T : Ts)
		{
			FWbTown W;
			W.Id = T.id; W.Name = UTF8_TO_TCHAR(T.name.c_str()); W.Centre = FIntPoint(T.cx, T.cy);
			W.Tiles = FIntRect(T.lo_x, T.lo_y, T.hi_x + 1, T.hi_y + 1);
			W.Anchor = Wb::ToUE(T.label_x, T.label_y, T.label_z);
			W.Houses = T.houses;
			// stand-in: people by houses, tiers at 600, 1,200 and 3,000
			W.Size = T.houses * 40;
			W.Tier = W.Size >= 3000 ? EWbTownTier::City : W.Size >= 1200 ? EWbTownTier::Town : W.Size >= 600 ? EWbTownTier::Village : EWbTownTier::Hamlet;
			W.NextTierAt = W.Tier == EWbTownTier::Hamlet ? 600 : W.Tier == EWbTownTier::Village ? 1200 : W.Tier == EWbTownTier::Town ? 3000 : 0;
			const int32 TierFrom = W.Tier == EWbTownTier::Hamlet ? 0 : W.Tier == EWbTownTier::Village ? 600 : W.Tier == EWbTownTier::Town ? 1200 : 3000;
			W.TierProgress = W.NextTierAt > 0 ? FMath::Clamp(float(W.Size - TierFrom) / float(W.NextTierAt - TierFrom), 0.0f, 1.0f) : 1.0f;
			W.Picture = FWbAgeImpl::TierPicture(W.Tier); W.TierName = FWbAgeImpl::TierName(W.Tier);
			for (int32 J = 0; J < SitesV.Num(); ++J)
			{
				FWbSite& S = SitesV[J];
				if (S.Kind != EWbSiteKind::Station) { continue; }
				// a station serves the town when a house lies within reach of its platforms (stand-in: of its bounds)
				bool bNear = false;
				for (int32 Y = S.Tiles.Min.Y - Reach; Y < S.Tiles.Max.Y + Reach && !bNear; ++Y)
				{
					for (int32 X = S.Tiles.Min.X - Reach; X < S.Tiles.Max.X + Reach && !bNear; ++X)
					{
						if (X < 0 || Y < 0 || X >= C.width() || Y >= C.height()) { continue; }
						const wbg::Tile Tt = C.tile(X, Y);
						bNear = Tt.house && Tt.town == T.id;
					}
				}
				if (!bNear) { continue; }
				W.Stations.Add(J); W.bServed = true;
				if (!S.Town) { S.Town = T.id; }
				if (bAgeStandIn && bGameMap)
				{
					S.PassengerCap = 60;
					S.Passengers = bShow ? int32(FMath::Fmod(Now * 0.7 + S.Id * 7.0, 60.0)) : 0;
					const int32 Pg = GoodIndex(TEXT("passengers"));
					if (Pg >= 0) { S.Gives.AddUnique(Pg); }
				}
				W.Waiting += S.Passengers;
			}
			W.Pace = W.bServed ? 1 : 0;
			const TCHAR* WantIds[2] = { TEXT("timber"), TEXT("coal") };
			for (const TCHAR* Id : WantIds)
			{
				FWbTownWant Wt;
				Wt.Good = GoodIndex(Id); Wt.Picture = FWbAgeImpl::GoodPic(*this, Wt.Good);
				Wt.bOpen = false; Wt.LockedBy = TEXT("town_supplies"); Wt.LockedPicture = TEXT("node_town_supplies");
				W.Wants.Add(Wt);
			}
			for (const FWbTown& O : Old) { if (O.Id == W.Id) { W.GrewAt = O.GrewAt; W.TierAt = O.TierAt; W.GrewTile = O.GrewTile; } }
			if (int32* Was = St.HousesWas.Find(W.Id))
			{
				if (W.Houses > *Was && St.bPrimed) { W.GrewAt = Now; PostWorld(EWbWorldEventKind::HouseBuilt, W.Id, W.Picture, W.Centre, W.Anchor); }
				*Was = W.Houses;
			}
			else { St.HousesWas.Add(W.Id, W.Houses); }
			if (uint8* Was = St.TierWas.Find(W.Id))
			{
				if (uint8(W.Tier) > *Was && St.bPrimed)
				{
					W.TierAt = Now;
					PostWorld(EWbWorldEventKind::TownTier, W.Id, W.Picture, W.Centre, W.Anchor);
					PostNews(EWbNewsKind::TownGrew, W.Picture, FString::Printf(TEXT("%s is a %s now"), *W.Name, *W.TierName.ToLower()), W.Centre);
					if (NewsV.Num()) { NewsV[0].Town = W.Id; }
				}
				*Was = uint8(W.Tier);
			}
			else { St.TierWas.Add(W.Id, uint8(W.Tier)); }
			if (Largest < 0 || W.Houses > TownsV[Largest].Houses) { Largest = TownsV.Num(); }
			TownsV.Add(W);
		}
		// stand-in with age.standin_show: one building site in the largest town, going round every 40 seconds
		if (bShow && TownsV.IsValidIndex(Largest))
		{
			FWbTown& W = TownsV[Largest];
			W.Growth = float(FMath::Fmod(Now - St.Began, 40.0) / 40.0);
			W.Pace = 2;
			for (int32 Y = W.Tiles.Min.Y; Y < W.Tiles.Max.Y && W.Sites.Num() == 0; ++Y)
			{
				for (int32 X = W.Tiles.Min.X; X < W.Tiles.Max.X && W.Sites.Num() == 0; ++X)
				{
					const wbg::Tile Tt = C.tile(X, Y);
					if (Tt.water || Tt.taken() || Tt.pieces || Tt.station || Tt.depot || Tt.works) { continue; }
					int32 Turn = -1;
					if (X + 1 < C.width() && C.tile(X + 1, Y).road) { Turn = 0; }
					else if (Y + 1 < C.height() && C.tile(X, Y + 1).road) { Turn = 1; }
					else if (X > 0 && C.tile(X - 1, Y).road) { Turn = 2; }
					else if (Y > 0 && C.tile(X, Y - 1).road) { Turn = 3; }
					if (Turn < 0) { continue; }
					FWbBuildSite B;
					B.Id = 1; B.Town = W.Id; B.Tile = FIntPoint(X, Y); B.World = FWbAgeImpl::TileWorld(Game, X + 0.5, Y + 0.5); B.Turn = Turn;
					B.Progress = W.Growth; B.StartedAt = Now - W.Growth * 40.0;
					W.Sites.Add(B);
				}
			}
		}
	}

	// ---- passengers behind the people on platforms ----
	PlatformsV.Reset();
	for (const FWbSite& S : SitesV)
	{
		if (S.Kind != EWbSiteKind::Station) { continue; }
		FWbPlatformPeople P;
		P.Station = S.Id; P.Town = S.Town; P.Waiting = S.Passengers; P.Cap = S.PassengerCap;
		for (const wbg::PlatformView& V : C.station_view(S.Id).tiles) { P.Tiles.Add(FIntPoint(V.x, V.y)); }
		const int32 Pg = GoodIndex(TEXT("passengers"));
		for (const FWbLoadingAt& A : LoadingV) { if (A.Station == S.Id && A.Good == Pg) { P.Train = A.Train; (A.bLoading ? P.bBoarding : P.bAlighting) = true; } }
		for (int32 I = GoodsEventsV.Num() - 1; I >= 0 && Now - GoodsEventsV[I].At < 8.0; --I)
		{
			const FWbGoodsEvent& E = GoodsEventsV[I];
			if (E.Station == S.Id && E.Kind == EWbGoodsEventKind::Alighted) { P.JustAlighted += E.Count; P.ChangedAt = FMath::Max(P.ChangedAt, E.At); }
		}
		PlatformsV.Add(P);
	}

	// ---- the age ----
	if (AgesV.Num() == 0)
	{
		static const TCHAR* Names[6] = { TEXT("The first age"), TEXT("The second age"), TEXT("The third age"), TEXT("The fourth age"), TEXT("The fifth age"), TEXT("The sixth age") };
		for (int32 I = 0; I < 6; ++I)
		{
			FWbAge A;
			A.Index = I; A.Id = FName(*FString::Printf(TEXT("age_%d"), I + 1)); A.Picture = A.Id; A.Name = Names[I];
			A.bInGame = I == 0;
			AgesV.Add(A);
		}
	}
	{
		FWbAge& A = AgesV[0];
		A.bCurrent = true; A.NodesOpen = 0; A.NodesTotal = 0; A.Gate = -1;
		for (const FWbNode& N : NodesV)
		{
			if (N.Age != 0) { continue; }
			++A.NodesTotal; A.NodesOpen += N.State == EWbNodeState::Open ? 1 : 0;
			if (N.bGate) { A.Gate = N.Index; }
		}
		const bool bWas = A.bDone;
		A.bDone = NodesV.IsValidIndex(A.Gate) && NodesV[A.Gate].State == EWbNodeState::Open;
		if (A.bDone && !bWas)
		{
			if (St.bPrimed)
			{
				A.DoneAt = Now; bAgeEvent = true;
				PostWorld(EWbWorldEventKind::GateOpened, uint32(A.Gate), TEXT("age_2"), FIntPoint(-1, -1), Game->GetRig() ? Game->GetRig()->Target().Focus : FVector::ZeroVector);
				PostNews(EWbNewsKind::AgeDone, TEXT("age_2"), TEXT("The first age is done"), FIntPoint(-1, -1));
			}
		}
		bAgeDone = A.bDone;
		AgeV = 0;
	}
	// a node that opened: the world's event (the gate's own is bigger, above)
	for (const FWbNode& N : NodesV)
	{
		if (N.State != EWbNodeState::Open) { continue; }
		if (!St.NodeOpenWas.Contains(N.Id))
		{
			St.NodeOpenWas.Add(N.Id);
			if (St.bPrimed && !N.bGate) { PostWorld(EWbWorldEventKind::NodeOpened, uint32(N.Index), N.Picture, FIntPoint(-1, -1), Game->GetRig() ? Game->GetRig()->Target().Focus : FVector::ZeroVector); }
		}
	}

	// ---- the guide: the pulse, with where it is about ----
	{
		FWbGuide Gd;
		Gd.Button = PulseV; Gd.Node = SelectedV;
		const FString B = PulseV.ToString();
		bool bCampServed = false, bWorks = false, bWorksServed = false;
		for (const FWbSite& S : SitesV)
		{
			if (S.Kind == EWbSiteKind::Source && S.Source == 0) { bCampServed |= S.bServed; }
			if (S.Kind == EWbSiteKind::Works) { bWorks = true; bWorksServed |= S.bServed; }
		}
		auto Ring = [&Gd](const FWbSite& S, const TCHAR* Kind)
		{
			FWbGuideRing R;
			R.Kind = Kind; R.Picture = S.Picture; R.Id = S.Id; R.Tiles = S.Tiles;
			R.World = S.Anchor; R.RadiusUU = float(FMath::Max(S.Tiles.Width(), S.Tiles.Height()) * Wb::TileUU * 0.75);
			Gd.Rings.Add(R);
		};
		const FVector Focus = Game->GetRig() ? Game->GetRig()->Target().Focus : FVector::ZeroVector;
		auto Nearest = [&](TFunctionRef<bool(const FWbSite&)> Want) -> const FWbSite*
		{
			const FWbSite* Best = nullptr; double Bd = 1e30;
			for (const FWbSite& S : SitesV) { if (Want(S)) { const double D = FVector::DistSquared2D(S.Anchor, Focus); if (D < Bd) { Bd = D; Best = &S; } } }
			return Best;
		};
		if (B == TEXT("research_open")) { Gd.Step = TEXT("choose_node"); }
		else if (B == TEXT("tool_station") && !bCampServed) { Gd.Step = TEXT("serve_camp"); if (const FWbSite* S = Nearest([](const FWbSite& X) { return X.Kind == EWbSiteKind::Source && X.Source == 0 && !X.bServed; })) { Ring(*S, TEXT("source")); } }
		else if (B == TEXT("tool_works")) { Gd.Step = TEXT("place_sawmill"); Gd.Tile = TEXT("works_kind_0"); }
		else if (B == TEXT("tool_station") && bWorks && !bWorksServed) { Gd.Step = TEXT("serve_works"); if (const FWbSite* S = Nearest([](const FWbSite& X) { return X.Kind == EWbSiteKind::Works && !X.bServed; })) { Ring(*S, TEXT("works")); } }
		else if (B == TEXT("tool_station")) { Gd.Step = TEXT("more_stations"); }
		else if (B == TEXT("tool_depot")) { Gd.Step = TEXT("build_depot"); }
		else if (B.StartsWith(TEXT("open_depot_")))
		{
			int32 Engines = 0;
			for (const wbg::TrainInfo& I : Infos) { Engines += I.has_engine ? 1 : 0; }
			Gd.Step = Engines == 0 ? TEXT("buy_train") : TEXT("second_train");
			const wbg::DepotView Dv = C.depot_view(uint32(FCString::Atoi(*B.RightChop(11))));
			FWbGuideRing R;
			R.Kind = TEXT("depot"); R.Picture = TEXT("depot"); R.Id = Dv.id; R.Tiles = FIntRect(Dv.x, Dv.y, Dv.x + 1, Dv.y + 1);
			R.World = FWbAgeImpl::TileWorld(Game, Dv.x + 0.5, Dv.y + 0.5); R.RadiusUU = 1100.0f;
			Gd.Rings.Add(R);
		}
		else if (B == TEXT("tool_track"))
		{
			Gd.Step = TEXT("link_towns");
			// the two towns nearest the view that are not linked yet
			TArray<const FWbTown*> By;
			for (const FWbTown& T : TownsV) { By.Add(&T); }
			By.Sort([&Focus](const FWbTown& A, const FWbTown& Bb) { return FVector::DistSquared2D(A.Anchor, Focus) < FVector::DistSquared2D(Bb.Anchor, Focus); });
			for (int32 I = 0; I < By.Num() && I < 2; ++I)
			{
				FWbGuideRing R;
				R.Kind = TEXT("town"); R.Picture = By[I]->Picture; R.Id = By[I]->Id; R.Tiles = By[I]->Tiles;
				R.World = FWbAgeImpl::TileWorld(Game, By[I]->Centre.X + 0.5, By[I]->Centre.Y + 0.5); R.RadiusUU = 2400.0f;
				Gd.Rings.Add(R);
			}
		}
		if (NodesV.IsValidIndex(SelectedV))
		{
			const FWbNode& N = NodesV[SelectedV];
			for (int32 I = 0; I < N.Deeds.Num(); ++I) { if (!N.Deeds[I].bDone) { Gd.Deed = I; if (N.Deeds[I].Good >= 0) { Gd.Good = N.Deeds[I].Picture; } break; } }
		}
		if (Gd.Step != St.StepWas) { St.StepWas = Gd.Step; St.StepSince = Now; }
		Gd.Since = St.StepSince;
		// never nagging: after three minutes with no answer the step goes quiet until it changes
		Gd.bQuiet = !Gd.Step.IsNone() && Now - St.StepSince > FWbTune::Get().F(TEXT("guide.quiet_after_s"), 180.0f);
		GuideV = Gd;
	}

	St.bPrimed = true;
}

bool FWbChain::ActionAge(const FString& Id)
{
	if (!Game) { return false; }
	if (Id.StartsWith(TEXT("open_town_")))
	{
		const uint32 T = uint32(FCString::Atoi(*Id.RightChop(10)));
		OpenTownV = Town(T) ? T : 0; OpenSiteV = 0;
		if (OpenTownV) { Game->ClosePanel(); }
		return true;
	}
	if (Id == TEXT("close_town")) { OpenTownV = 0; return true; }
	if (Id.StartsWith(TEXT("open_site_")))
	{
		const uint32 S = uint32(FCString::Atoi(*Id.RightChop(10)));
		OpenSiteV = 0;
		for (const FWbSite& X : SitesV) { if (X.Kind != EWbSiteKind::Station && X.Id == S) { OpenSiteV = S; } }
		OpenTownV = 0;
		if (OpenSiteV) { Game->ClosePanel(); }
		return true;
	}
	if (Id == TEXT("close_site")) { OpenSiteV = 0; return true; }
	if (Id.StartsWith(TEXT("go_town_")) || Id.StartsWith(TEXT("go_site_")))
	{
		const uint32 N = uint32(FCString::Atoi(*Id.RightChop(8)));
		FVector P = FVector::ZeroVector; bool bFound = false;
		if (Id.StartsWith(TEXT("go_town_"))) { if (const FWbTown* T = Town(N)) { P = Wb::ToUE(T->Centre.X + 0.5, T->Centre.Y + 0.5, 0.0); bFound = true; } }
		else { for (const FWbSite& X : SitesV) { if (X.Kind != EWbSiteKind::Station && X.Id == N) { P = X.Anchor; bFound = true; } } }
		if (bFound && Game->GetRig()) { Game->GetRig()->Target().Focus.X = P.X; Game->GetRig()->Target().Focus.Y = P.Y; }
		return true;
	}
	if (Id == TEXT("age_continue")) { bAgeEvent = false; return true; }
	return false;
}
