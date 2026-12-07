// Step 2b: the first age's views (WbChain.h, "2b"; the notes of step 2b-first-age, the notes of step 2b): towns, fuel
// and the crawl, passengers, goods on the move as events with a place, the age and its gate, what the life helpers
// read, the guide. Read from the core through the facade; where the core's age is not in yet the views hold stand-in
// data (IsAgeStandIn()).
#include "WbChain.h"
#include "Ui/WbUiCore.h"     // step 4a: the fuel pictures
#include "WbTrains.h"     // step 3 round 2: a train to ring
#include "WbAudio.h"
#include "WbCamera.h"
#include "WbChainDraw.h"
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
	int32 SerialSeen = 0;     // step 3 round 2: UWbGame::ExecSerial last frame
	TSet<uint32> CrawlWas;
	TMap<uint32, bool> WorkingWas;
	TMap<uint32, bool> DormantWas;
	TMap<uint64, double> LoadingSince;      // train * 256 + good
	TMap<uint32, uint32> LastStation;       // train -> the station it last stood at
	TMap<uint32, double> GrewAt, TierAt, WokeAt;
	TMap<uint32, FIntPoint> GrewTile;
	TMap<uint64, int64> Delivered;          // town * 256 + good -> delivered in all
	TMap<uint64, double> DeliveredAt;
	FName StepWas;
	double StepSince = 0.0;
	double Began = 0.0;                     // FPlatformTime::Seconds() of the reset
	uint64 EventSeq = 0;                    // the core's chain events seen here (the age's kinds)
	int32 BurnOwed = 0;                     // coal burnt and not yet shown as an event
	int32 BurnOwedDiesel = 0;               // step 4a: diesel burnt, the same way
	bool bDieselNews = false;
	double CoalNewsAt = -1e9, DieselNewsAt = -1e9;     // step 4a: when they were last told               // step 4a: the diesel's "trains crawl" told (until diesel is back)
	double BurnShownAt = 0.0;
	int32 BurnTurn = 0;
	TSet<FName> NodeOpenWas;
	FWbGuide ShownGuide;                    // step 3 round 2: the guide as shown, and the step waiting to be shown
	FName CandStep, CandButton;
	double CandSince = 0.0;
	uint32 ShownExec = ~0u;
	// read again only when the core says they changed (they change twice a second at most): every frame costs
	std::vector<wbg::Town> TownsRead;
	std::vector<wbg::TownGrowthInfo> GrowthsRead;
	uint64 TownsRev = ~0ull, TownsMapRev = ~0ull;
	TMap<uint32, TArray<FWbTownBuilding>> TownBuildings;    // by town, counted when its houses change
	TMap<uint32, int32> TownBuildingsKey;
	TMap<uint32, int32> Rebuilt;
	TMap<uint32, double> RebuiltAt;
	TMap<uint32, TArray<FIntPoint>> PlatformTiles;
	uint64 PlatformsMapRev = ~0ull;
	double StarvedSince = -1.0;
	bool bCoalNews = false;
	// the wait (playtest 2b findings 1 and 7)
	double ActAt = 0.0;                     // FPlatformTime::Seconds() of the player's last command (a build, a buy, a refusal)
	TMap<int32, int32> WaitBase;            // node * 16 + deed -> what fed it when its wait ring was first shown
	TSet<int32> WaitAnswered;               // a source was added since: that deed is never ringed again
	TMap<int32, TArray<TPair<int64, int64>>> DeedHist;  // node * 16 + deed -> (tick, have), one sample every 3 s of game time
	uint64 DeedSampledAt = 0;
	TMap<uint32, uint32> SceneryStop;       // a coach train on a map without the age: the station it last stood at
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
	/** The front of a house on an edge (0 W, 1 E, 2 S, 3 N), as wbg::House::yaw_deg has it. */
	static float FacingYaw(uint8 Facing)
	{
		static const float Yaw[4] = { 180.f, 0.f, 270.f, 90.f };
		return Yaw[Facing & 3];
	}
};

void FWbChain::ResetAge()
{
	AgeState = MakeShared<FWbAgeState>();
	AgeState->Began = FPlatformTime::Seconds();
	AgeState->ActAt = AgeState->Began;
	TownsV.Reset();
	VehiclesV.Reset();
	CrawlingV.Reset();
	AgesV.Reset();
	LoadingV.Reset();
	PlatformsV.Reset();
	GuideV = FWbGuide();
	HoursV = 0.0;     // a loaded game sets its own after the load (WbSave.cpp)
	HousesBuilt = 0; SitesBegun = 0; GateEvents = 0;
	AgeV = 0; bAgeDone = false; bAgeEvent = false;
	// step 3: a turn playing when the map changed ends with it (its houses and pits belong to that map)
	TurnPending = 0; AgeSeenNumber = 0;
	{ const uint64 Serial = TurnV.Serial; TurnV = FWbTurn(); TurnV.Serial = Serial; }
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
	// sound-3: goods landing in a wagon or coming off it, at the place
	if (Kind == EWbGoodsEventKind::Loaded || Kind == EWbGoodsEventKind::Unloaded)
	{
		const FWbGood* Gd = Good(InGood);
		const FName Name = !Gd ? NAME_None : Gd->Id == TEXT("iron_ore") ? FName(TEXT("ore")) : Gd->Id;
		UWbAudio::Works(Kind == EWbGoodsEventKind::Loaded ? EWbWorldSound::Load : EWbWorldSound::Unload, World, Station, Name);
	}
	if (Tile.X >= 0) { GoodsEventCounts.FindOrAdd(int32(Kind) * 256 + InGood) += 1; }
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
	const bool bAge = C.age_rules();
	bAgeRules = bAge;
	const FVector Focus = Game->GetRig() ? Game->GetRig()->Target().Focus : FVector::ZeroVector;

	// ---- every site: the 2b fields the 2a fill does not set, and what changed at it ----
	for (FWbSite& S : SitesV)
	{
		S.StallPicture = FWbAgeImpl::StallPicture(EWbStall(S.Stall));
		if (S.Kind == EWbSiteKind::Station)
		{
			S.KindId = TEXT("station");
			if (bAge)
			{
				const wbg::StationPeopleInfo P = C.station_people(S.Id);
				S.Town = P.town; S.Passengers = P.waiting; S.PassengerCap = P.town ? P.cap : 0;
				for (uint8 G : P.town_takes) { S.TakesGoods.AddUnique(G); }
			}
			continue;
		}
		if (double* W = St.WokeAt.Find(S.Id)) { S.WokeAt = *W; }
		if (bool* Was = St.DormantWas.Find(S.Id))
		{
			if (*Was && !S.bDormant && St.bPrimed) { S.WokeAt = Now; St.WokeAt.Add(S.Id, Now); PostWorld(EWbWorldEventKind::SourceWoke, S.Id, S.Picture, S.Tiles.Min, S.Anchor); }
			*Was = S.bDormant;
		}
		else { St.DormantWas.Add(S.Id, S.bDormant); }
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
			FString Key = UTF8_TO_TCHAR(M.key.c_str());
			Key.RemoveFromStart(TEXT("vehicle_"));
			V.Kind = uint8(M.kind); V.Id = FName(*Key); V.Name = UTF8_TO_TCHAR(M.name.c_str());
			V.Picture = FName(*(FString(TEXT("veh_")) + Key));
			V.bEngine = M.engine; V.TopSpeedKmh = M.top_speed_kmh; V.PowerKw = M.power_kw;
			uint8 G = 0; int32 Cap = 0;
			if (!M.engine && wbg::Core::vehicle_carries(M.kind, G, Cap)) { V.Good = G; V.GoodPicture = FWbAgeImpl::GoodPic(*this, G); V.Capacity = Cap; V.bPeople = wbg::Core::good_people(G); }
			const int32 Burn = M.engine ? wbg::Core::fuel_per_minute(M.kind, 0) : 0;
			if (Burn > 0)
			{
				// step 4a (rule 27): a diesel burns diesel, from its own well; the buy tile and the card show the diesel can
				const bool bDiesel = wbg::is_diesel(M.kind);
				V.bBurns = true; V.FuelGood = GoodIndex(bDiesel ? TEXT("diesel") : TEXT("coal"));
				V.FuelPicture = bDiesel ? (FWbUiPictures::Get().Has(TEXT("fuel_diesel")) ? FName(TEXT("fuel_diesel")) : FName(TEXT("good_diesel"))) : FName(TEXT("good_coal"));
				V.BurnPerMinute = float(Burn);
			}
			VehiclesV.Add(V);
		}
		VehiclesV.StableSort([](const FWbVehicleInfo& A, const FWbVehicleInfo& B) { return A.bEngine && !B.bEngine; });
	}
	for (FWbVehicleInfo& V : VehiclesV)
	{
		const FWbLock L = Lock(FName(*FString::Printf(TEXT("buy_%d"), int32(V.Kind))));
		V.bLocked = L.bLocked; V.LockedBy = L.Node; V.LockedPicture = L.NodePicture;
		// the age's vehicles are not offered on a map without the age (step 2a's game)
		V.bInAge = bAge || bSandbox || V.Kind <= 5;
		// step 3: a tender is never bought alone (it comes with its engine); a vehicle a later age's node opens is not
		// offered before that age has begun (the first age's tray stays as it was); what a wagon carries now (the
		// covered van bricks from Brick and stone on, 30 with Steel wagons)
		if (wbg::is_tender(wbg::VehicleKind(V.Kind))) { V.bInAge = false; }
		if (V.bLocked && !bSandbox) { for (const FWbNode& N : NodesV) { if (N.Id == V.LockedBy && N.Age > AgeV) { V.bInAge = false; } } }
		if (V.bLocked && !bSandbox && !V.LockedBy.IsNone() && !NodesV.ContainsByPredicate([&](const FWbNode& N) { return N.Id == V.LockedBy; })) { V.bInAge = false; }     // its node is not even listed yet
		if (!V.bEngine)
		{
			uint8 G = 0; int32 Cap = 0;
			if (C.vehicle_carries_now(wbg::VehicleKind(V.Kind), G, Cap)) { V.Good = G; V.GoodPicture = FWbAgeImpl::GoodPic(*this, G); V.Capacity = Cap; V.bPeople = wbg::Core::good_people(G); }
		}
	}

	// ---- goods on the move: what works made, what trains took on and set down ----
	TMap<int32, int32> Explained;     // good -> what the events below did to the stock
	for (FWbSite& S : SitesV)
	{
		if (S.Kind == EWbSiteKind::Station) { continue; }
		int64& Was = St.Made.FindOrAdd(S.Id, int64(S.Made));
		const int32 D = int32(int64(S.Made) - Was);
		Was = S.Made;
		if (D <= 0 || !St.bPrimed) { continue; }
		S.LastMadeAt = Now;
		if (S.Kind != EWbSiteKind::Works) { continue; }     // a source's goods count when a train takes them
		const int32 G = S.Makes.Num() ? S.Makes[0].Good : GoodIndex(TEXT("timber"));
		PostGoods(EWbGoodsEventKind::Made, G, D, D, FIntPoint((S.Tiles.Min.X + S.Tiles.Max.X) / 2, (S.Tiles.Min.Y + S.Tiles.Max.Y) / 2), S.Anchor, 0, 0, S.Id);
		Explained.FindOrAdd(G) += D;
	}
	LoadingV.Reset();
	CrawlingV.Reset();
	TSet<uint64> SeenAboard;
	const std::vector<wbg::TrainInfo> Infos = C.train_infos();
	const int32 People = GoodIndex(TEXT("passengers"));
	TArray<uint32> Burners;     // trains under way whose engine burns coal
	TArray<uint32> BurnersDiesel;     // step 4a: ... diesel
	for (const wbg::TrainInfo& I : Infos)
	{
		if (!I.has_engine) { continue; }
		if (I.crawling) { CrawlingV.Add(I.id); }
		UWbAudio::OnTrainCrawl(I.id, I.crawling);     // sound-3: its chuff wheezes while it crawls
		if (bAge && !I.depot && !I.standing && !I.stopped) { const wbg::TrainFuelInfo Tf = C.train_fuel(I.id); if (Tf.burns) { (int32(Tf.good) == wbg::Core::fuel_good(1) ? BurnersDiesel : Burners).Add(I.id); } }     // step 4a: by fuel
		// playtest 2b (ui-alive's passenger flights at the demo's stops): on a map without the age the core's coaches carry
		// nobody, so nothing boarded or alighted. As scenery only: when a coach train comes to stand at a station, some
		// alight and some board (a few per coach, fixed by the train and the station), Stock 0, counted nowhere.
		if (!bAge && People >= 0)
		{
			int32 Coaches = 0;
			for (wbg::VehicleKind K : I.vehicles) { Coaches += K == wbg::VehicleKind::Coach ? 1 : 0; }
			uint32& Was = St.SceneryStop.FindOrAdd(I.id, 0);     // the station it last stood at (a stop elsewhere is a new one)
			const uint32 Now_ = I.standing && !I.depot ? I.status_station : 0;
			if (Coaches > 0 && Now_ != 0 && Now_ != Was && St.bPrimed)
			{
				if (const FWbSite* Ss = Site(EWbSiteKind::Station, Now_))
				{
					const FIntPoint Tile((Ss->Tiles.Min.X + Ss->Tiles.Max.X) / 2, (Ss->Tiles.Min.Y + Ss->Tiles.Max.Y) / 2);
					const uint32 Hh = (I.id * 2654435761u) ^ (Now_ * 40503u);
					const int32 Off = Coaches * (4 + int32(Hh % 7u)), On = Coaches * (3 + int32((Hh >> 8) % 8u));
					PostGoods(EWbGoodsEventKind::Alighted, People, Off, 0, FIntPoint(-1, -1), Ss->Anchor, I.id, Now_, 0, Ss->Town);
					if (GoodsEventsV.Num()) { GoodsEventsV.Last().bScenery = true; GoodsEventsV.Last().Tile = Tile; }
					PostGoods(EWbGoodsEventKind::Boarded, People, On, 0, FIntPoint(-1, -1), Ss->Anchor, I.id, Now_, 0, Ss->Town);
					if (GoodsEventsV.Num()) { GoodsEventsV.Last().bScenery = true; GoodsEventsV.Last().Tile = Tile; }
					++SceneryPeopleEvents;
				}
			}
			if (Now_ != 0) { Was = Now_; }     // a train that stands, rolls a little and stands again at one platform: one stop
		}
		const wbg::TrainLoad L = C.train_cargo(I.id);
		TMap<int32, int32> Tot;
		for (const wbg::VehicleLoad& V : L.vehicles) { if (V.carries) { Tot.FindOrAdd(V.good) += V.amount; } }
		// the station it stands at; a load that changed while it has already pulled out (the clock on Fast) is still
		// that station's: the one it stood at last
		uint32 StationId = I.standing ? I.status_station : 0;
		if (StationId) { St.LastStation.Add(I.id, StationId); }
		const uint32 EventStation = StationId ? StationId : St.LastStation.FindRef(I.id);
		const FWbSite* StSite = StationId ? Site(EWbSiteKind::Station, StationId) : nullptr;
		const FWbSite* EvSite = EventStation ? Site(EWbSiteKind::Station, EventStation) : nullptr;
		for (const auto& KV : Tot)
		{
			const uint64 Key = uint64(I.id) * 256ull + uint64(KV.Key);
			SeenAboard.Add(Key);
			int32* Was = St.Aboard.Find(Key);
			const int32 D = Was ? KV.Value - *Was : 0;
			if (Was) { *Was = KV.Value; } else { St.Aboard.Add(Key, KV.Value); }
			const FWbGood* Gd = Good(KV.Key);
			const bool bPeople = Gd && Gd->bPeople;
			if (D != 0 && St.bPrimed && EvSite)
			{
				const bool bCounts = Gd && Gd->bRaw && Gd->bStock;     // a raw stock good (coal) counts in the stock when loaded
				const FIntPoint Tile((EvSite->Tiles.Min.X + EvSite->Tiles.Max.X) / 2, (EvSite->Tiles.Min.Y + EvSite->Tiles.Max.Y) / 2);
				if (D > 0) { PostGoods(bPeople ? EWbGoodsEventKind::Boarded : EWbGoodsEventKind::Loaded, KV.Key, D, bCounts ? D : 0, Tile, EvSite->Anchor, I.id, EventStation, 0, EvSite->Town); if (bCounts) { Explained.FindOrAdd(KV.Key) += D; } }
				else { PostGoods(bPeople ? EWbGoodsEventKind::Alighted : EWbGoodsEventKind::Unloaded, KV.Key, -D, 0, Tile, EvSite->Anchor, I.id, EventStation, 0, EvSite->Town); }
			}
			// what the crane and the men at the loading bank read
			if (StSite && (L.loading || L.unloading) && (D != 0 || St.LoadingSince.Contains(Key)))
			{
				FWbLoadingAt A;
				A.Train = I.id; A.Station = StationId; A.Good = KV.Key; A.bLoading = D > 0 || (D == 0 && L.loading && !L.unloading);
				A.Since = St.LoadingSince.FindOrAdd(Key, Now);
				double Best = 1e18;
				const wbg::StationView Sv = C.station_view(StationId);
				for (int32 J : StSite->Linked)
				{
					if (!SitesV.IsValidIndex(J) || bPeople) { continue; }
					const FWbSite& W = SitesV[J];
					bool bFits = false;
					for (const FWbGoodCount& X : (A.bLoading ? W.Outputs : W.Inputs)) { bFits |= X.Good == KV.Key; }
					if (!bFits) { continue; }
					A.Site = J;
					const FVector2D Wc((W.Tiles.Min.X + W.Tiles.Max.X) * 0.5, (W.Tiles.Min.Y + W.Tiles.Max.Y) * 0.5);
					for (const wbg::PlatformView& P : Sv.tiles)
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
	}
	for (auto It = St.Aboard.CreateIterator(); It; ++It) { if (!SeenAboard.Contains(It.Key())) { It.RemoveCurrent(); } }
	// where a train is now (the crawl's events, the coal it burns)
	auto TrainWorld = [&C](uint32 Id, FVector& Out, FIntPoint& OutTile)
	{
		for (const wbg::Train& T : C.trains(0.0f))
		{
			if (T.id != Id || T.vehicles.empty()) { continue; }
			const wbg::Vehicle& V = T.vehicles[0];
			Out = Wb::ToUE(V.x, V.y, V.z) + FVector(0, 0, 350.0); OutTile = FIntPoint(T.head_x, T.head_y);
			return true;
		}
		return false;
	};
	for (uint32 T : CrawlingV)
	{
		if (St.CrawlWas.Contains(T) || !St.bPrimed) { continue; }
		FVector W = Focus; FIntPoint Tile(-1, -1);
		TrainWorld(T, W, Tile);
		PostWorld(EWbWorldEventKind::CrawlBegan, T, TEXT("stall_no_fuel"), Tile, W);
	}
	for (uint32 T : St.CrawlWas)
	{
		if (CrawlingV.Contains(T) || !St.bPrimed) { continue; }
		FVector W = Focus; FIntPoint Tile(-1, -1);
		TrainWorld(T, W, Tile);
		PostWorld(EWbWorldEventKind::CrawlEnded, T, TEXT("good_coal"), Tile, W);
	}
	St.CrawlWas = CrawlingV;

	// ---- the stock: what the events above do not explain was spent (a build), given back (undo) or burnt (fuel) ----
	const FWbTools& Tl = Game->Tools();
	// (every command of the player's counts: the tools', a panel's, a script's; UWbGame::Exec counts them all)
	const bool bExec = Tl.ExecCount != St.ExecSeen || Game->ExecSerial != St.SerialSeen;
	St.ExecSeen = Tl.ExecCount;
	St.SerialSeen = Game->ExecSerial;
	if (bExec) { St.ActAt = Now; }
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
		const FVector Where = Tl.HoverTile.X >= 0 ? FWbAgeImpl::TileWorld(Game, Tl.HoverTile.X + 0.5, Tl.HoverTile.Y + 0.5, 200.0) : Focus;
		if (Rest < 0 && bExec) { PostGoods(EWbGoodsEventKind::Spent, Gd.Index, -Rest, Rest, Tile, Where); }
		else if (Rest < 0 && Gd.bFuel) { (Gd.Id == TEXT("diesel") ? St.BurnOwedDiesel : St.BurnOwed) += -Rest; }
		// step 3 round 2 (the second tester's moment 1): goods the core spent with no build of the player's (a town on
		// a timber line builds with the company's planks, core/src/age.cpp) are not the player's payment: no picture
		// at the pointer, and the tray's trend counts them (it showed a rise while the planks fell)
		else if (Rest < 0) {}
		else if (Rest > 0) { PostGoods(EWbGoodsEventKind::Refund, Gd.Index, Rest, Rest, Tile, Where); }
	}
	// coal burnt: shown a few at a time, from the strip to an engine that burns it (each in its turn)
	if (St.BurnOwed > 0 && (St.BurnOwed >= 3 || Now - St.BurnShownAt > 4.0))
	{
		FVector W = Focus; FIntPoint Tile(-1, -1);
		uint32 Who = 0;
		if (Burners.Num()) { Who = Burners[St.BurnTurn++ % Burners.Num()]; TrainWorld(Who, W, Tile); }
		PostGoods(EWbGoodsEventKind::Burned, GoodIndex(TEXT("coal")), St.BurnOwed, -St.BurnOwed, Tile, W, Who);
		St.BurnOwed = 0; St.BurnShownAt = Now;
	}
	if (St.BurnOwedDiesel > 0 && (St.BurnOwedDiesel >= 3 || Now - St.BurnShownAt > 4.0))
	{
		FVector W = Focus; FIntPoint Tile(-1, -1);
		uint32 Who = 0;
		if (BurnersDiesel.Num()) { Who = BurnersDiesel[St.BurnTurn++ % BurnersDiesel.Num()]; TrainWorld(Who, W, Tile); }
		PostGoods(EWbGoodsEventKind::Burned, GoodIndex(TEXT("diesel")), St.BurnOwedDiesel, -St.BurnOwedDiesel, Tile, W, Who);
		St.BurnOwedDiesel = 0; St.BurnShownAt = Now;
	}
	// the strip's 2b fields
	const wbg::FuelInfo CoalFuel = bAge ? C.fuel() : wbg::FuelInfo();
	const wbg::FuelInfo DieselFuel = bAge ? C.fuel_of(1) : wbg::FuelInfo();     // step 4a (rule 27): the diesel well's own view
	const int32 DieselGood = wbg::Core::fuel_good(1);
	for (FWbStockChip& Chip : StockV)
	{
		if (!Chip.bFuel || Chip.bLocked) { continue; }
		const wbg::FuelInfo& Fuel = Chip.Good == DieselGood ? DieselFuel : CoalFuel;
		Chip.BurnPerMinute = float(Fuel.burn_per_minute);
		Chip.MadePerMinute = Fuel.loaded_recent / 5.0f;
		Chip.MinutesLeft = float(Fuel.minutes_left);     // the core's: at the last five minutes' rate with nothing coming in
		Chip.bEmpty = Fuel.out;
		Chip.bLow = Fuel.low || Fuel.out;
	}

	// ---- the core's events of the age: towns, the gate, coal, sources ----
	TArray<wbg::ChainEventInfo> TownEvents;
	for (const wbg::ChainEventInfo& E : C.chain_events(St.EventSeq))
	{
		St.EventSeq = FMath::Max<uint64>(St.EventSeq, E.seq);
		// step 3: the age began. A save whose gate was open turns on the first tick after it is loaded (rule 23): its
		// event comes before or with the first fill, and plays all the same when it is that fresh
		if (E.kind == wbg::EvAgeBegan && (St.bPrimed || C.tick() <= E.tick + 3)) { TurnPending = FMath::Max(2, C.age_number()); continue; }
		if (!St.bPrimed || E.kind < 3) { continue; }
		if (E.kind == 3 || E.kind == 4 || E.kind == 9 || E.kind == 10) { TownEvents.Add(E); }
		else if (E.kind == 11)
		{
			PostNews(EWbNewsKind::CoalLow, TEXT("good_coal"), TEXT("Coal runs low"), FIntPoint(E.x, E.y), E.train);
			UWbAudio::Ui(EWbUiSound::LowCoal, TEXT("coal"));
			if (NewsV.Num()) { NewsV[0].Good = GoodIndex(TEXT("coal")); }
		}
		else if (E.kind == 6 && !St.bCoalNews && Now - St.CoalNewsAt > 60.0)     // step 4a: a stock flapping round nothing tells it once a minute at most (it told it 59 times in ten minutes)
		{
			St.bCoalNews = true; St.CoalNewsAt = Now;
			PostNews(EWbNewsKind::TrainCrawls, TEXT("stall_no_fuel"), TEXT("Out of coal: trains crawl"), FIntPoint(E.x, E.y), E.train);
			if (NewsV.Num()) { NewsV[0].Good = GoodIndex(TEXT("coal")); }
		}
		else if (E.kind == 7) { St.bCoalNews = false; }
		// step 4a (rule 27): the diesel well's own news, as coal's (DieselLow 15, DieselOut 16, DieselBack 17)
		else if (E.kind == wbg::EvDieselLow)
		{
			PostNews(EWbNewsKind::CoalLow, TEXT("good_diesel"), TEXT("Diesel runs low"), FIntPoint(E.x, E.y), E.train);
			UWbAudio::Ui(EWbUiSound::LowCoal, TEXT("diesel"));
			if (NewsV.Num()) { NewsV[0].Good = GoodIndex(TEXT("diesel")); }
		}
		else if (E.kind == wbg::EvDieselOut && !St.bDieselNews && Now - St.DieselNewsAt > 60.0)
		{
			St.bDieselNews = true; St.DieselNewsAt = Now;
			PostNews(EWbNewsKind::TrainCrawls, TEXT("stall_no_fuel"), TEXT("Out of diesel: trains crawl"), FIntPoint(E.x, E.y), E.train);
			if (NewsV.Num()) { NewsV[0].Good = GoodIndex(TEXT("diesel")); }
		}
		else if (E.kind == wbg::EvDieselBack) { St.bDieselNews = false; }
		else if (E.kind == 8)
		{
			// one icon for all the sources that woke: the camera goes to the one nearest the view
			bool bHave = false;
			for (const FWbNews& N : NewsV) { bHave |= N.Kind == EWbNewsKind::SourceWoke && Now - N.PostedAt < 2.0; }
			if (!bHave)
			{
				const FWbSite* Best = nullptr; double Bd = 1e30;
				uint8 Kind = 0;
				for (const wbg::WorksInfo& W : C.works()) { if (W.id == E.works) { Kind = W.kind; } }
				for (const FWbSite& S : SitesV)
				{
					if (S.Kind != EWbSiteKind::Source || S.Source != (Kind == 3 ? 2 : 1)) { continue; }
					const double D = FVector::DistSquared2D(S.Anchor, Focus);
					if (D < Bd) { Bd = D; Best = &S; }
				}
				PostNews(EWbNewsKind::SourceWoke, Kind == 3 ? TEXT("site_mine") : TEXT("site_pit"), Kind == 3 ? TEXT("The ore mines are open") : TEXT("The coal pits are open"),
					Best ? FIntPoint((Best->Tiles.Min.X + Best->Tiles.Max.X) / 2, (Best->Tiles.Min.Y + Best->Tiles.Max.Y) / 2) : FIntPoint(E.x, E.y));
			}
		}
	}

	// ---- towns ----
	{
		TownsV.Reset();
		auto StationIndex = [this](uint32 Id) { for (int32 J = 0; J < SitesV.Num(); ++J) { if (SitesV[J].Kind == EWbSiteKind::Station && SitesV[J].Id == Id) { return J; } } return -1; };
		if (St.TownsRev != C.towns_revision() || St.TownsMapRev != C.revision() || TownEvents.Num() > 0)
		{
			St.TownsRev = C.towns_revision(); St.TownsMapRev = C.revision();
			St.TownsRead = C.towns();
			St.GrowthsRead = bAge ? C.town_growths() : std::vector<wbg::TownGrowthInfo>();
		}
		const std::vector<wbg::Town>& Ts = St.TownsRead;
		const std::vector<wbg::TownGrowthInfo>& Gs = St.GrowthsRead;
		for (const wbg::Town& T : Ts)
		{
			FWbTown W;
			W.Id = T.id; W.Name = UTF8_TO_TCHAR(T.name.c_str()); W.Centre = FIntPoint(T.cx, T.cy);
			W.Tiles = FIntRect(T.lo_x, T.lo_y, T.hi_x + 1, T.hi_y + 1);
			W.Anchor = Wb::ToUE(T.label_x, T.label_y, T.label_z);
			W.Houses = T.houses; W.Size = T.houses;
			W.Tier = EWbTownTier(FMath::Clamp<int32>(wbg::Core::town_tier(uint32(FMath::Max(0, T.houses))), 0, 3));
			const wbg::TownGrowthInfo* G = nullptr;
			for (const wbg::TownGrowthInfo& X : Gs) { if (X.id == T.id) { G = &X; } }
			if (G)
			{
				W.Houses = int32(G->houses); W.Size = W.Houses;
				W.Tier = EWbTownTier(FMath::Clamp<int32>(G->tier, 0, 3));
				W.NextTierAt = int32(G->next_tier_houses);
				W.TierProgress = G->next_tier_houses > G->tier_from ? FMath::Clamp(float(G->houses - G->tier_from) / float(G->next_tier_houses - G->tier_from), 0.0f, 1.0f) : 1.0f;
				W.Growth = G->growth_need > 0 ? FMath::Clamp(float(G->growth) / float(G->growth_need), 0.0f, 1.0f) : 0.0f;
				// its pace: how many houses' worth of points it got in the last five minutes
				const float Worth = G->growth_need > 0 ? float(G->growth_recent) / float(G->growth_need) : 0.0f;
				W.Pace = !G->growing ? 0 : Worth >= 1.5f ? 3 : Worth >= 0.5f ? 2 : 1;
				W.bServed = !G->stations.empty();
				for (uint32 Sid : G->stations) { const int32 J = StationIndex(Sid); if (J >= 0) { W.Stations.Add(J); W.Waiting += SitesV[J].Passengers; } }
				W.Left = G->passengers_out; W.Arrived = G->passengers_in;
				W.PassengersPerMinute = G->passengers_recent / 5.0f;
				W.Room = int32(G->room); W.bWaits = G->waits_for_ask; W.GiftLeft = int32(G->gift_left); W.bBlocked = G->blocked; W.bHemmedIn = G->hemmed_in;     // 3d
				W.bLinked = G->passengers_in > 0 || G->passengers_out > 0;
				for (const wbg::TownWantInfo& X : G->wants)
				{
					FWbTownWant Wt;
					Wt.Good = X.good; Wt.Picture = FWbAgeImpl::GoodPic(*this, X.good);
					Wt.bOpen = G->wants_locked_by == 0;
					for (const FWbNode& N : NodesV) { if (G->wants_locked_by && N.CoreId == G->wants_locked_by) { Wt.LockedBy = N.Id; Wt.LockedPicture = N.Picture; } }
					// step 3: bricks are wanted from Brick towns on (their own lock, node 12), whatever the first age's goods say
					if (GoodsV.IsValidIndex(X.good) && GoodsV[X.good].Id == TEXT("bricks"))
					{
						Wt.bOpen = X.wanted; Wt.LockedBy = NAME_None; Wt.LockedPicture = NAME_None;
						if (!X.wanted) { for (const FWbNode& N : NodesV) { if (N.CoreId == 12) { Wt.LockedBy = N.Id; Wt.LockedPicture = N.Picture; } } }
					}
					Wt.Got = X.delivered;
					Wt.Fed = FMath::Clamp(X.recent / FWbTune::Get().F(TEXT("town.fed_full"), 60.0f), 0.0f, 1.0f);
					const uint64 Key = uint64(T.id) * 256ull + X.good;
					int64& Was = St.Delivered.FindOrAdd(Key, X.delivered);
					if (X.delivered > Was && St.bPrimed)
					{
						St.DeliveredAt.Add(Key, Now);
						// used up there: from the station to the town (the stock does not change)
						FVector At = FWbAgeImpl::TileWorld(Game, T.cx + 0.5, T.cy + 0.5, 300.0);
						uint32 Sid = 0;
						if (W.Stations.Num()) { At = SitesV[W.Stations[0]].Anchor; Sid = SitesV[W.Stations[0]].Id; }
						PostGoods(EWbGoodsEventKind::Delivered, X.good, int32(X.delivered - Was), 0, W.Centre, At, 0, Sid, 0, T.id);
					}
					Was = X.delivered;
					if (const double* A = St.DeliveredAt.Find(Key)) { Wt.GotAt = *A; }
					W.Wants.Add(Wt);
				}
				for (const wbg::SiteInfo& X : G->sites)
				{
					FWbBuildSite B;
					B.Id = uint32(X.y) * 4096u + uint32(X.x) + 1u; B.Town = T.id; B.Tile = FIntPoint(X.x, X.y);
					B.World = FWbAgeImpl::TileWorld(Game, X.x + 0.5, X.y + 0.5);
					const bool bLarge = X.house == 1 || X.house == 2 || X.house == 3 || X.house == 5 || X.house == 6;     // terrace, shop, inn, church, town hall
					B.Kind = X.kind == 1 ? 2 : bLarge ? 1 : 0;
					B.Size = bLarge ? 1 : 0;
					B.YawDeg = FWbAgeImpl::FacingYaw(X.facing);
					B.Turn = X.facing == 1 ? 0 : X.facing == 3 ? 1 : X.facing == 0 ? 2 : 3;
					// between the core's whole per cent: by the ticks left
					B.Progress = FMath::Clamp(X.progress / 100.0f, 0.0f, 1.0f);
					B.StartedAt = Now - double(C.tick() - X.started_tick) / 30.0;
					W.Sites.Add(B);
				}
			}
			W.Picture = FWbAgeImpl::TierPicture(W.Tier); W.TierName = FWbAgeImpl::TierName(W.Tier);
			for (const wbg::ChainEventInfo& E : TownEvents)
			{
				if (E.town != T.id) { continue; }
				const FVector At = FWbAgeImpl::TileWorld(Game, E.x + 0.5, E.y + 0.5, 200.0);
				if (E.kind == 9) { ++SitesBegun; PostWorld(EWbWorldEventKind::HouseStarted, T.id, TEXT("pic_site"), FIntPoint(E.x, E.y), At); }
				else if (E.kind == 10) { St.Rebuilt.FindOrAdd(T.id) += 1; St.RebuiltAt.Add(T.id, Now); St.TownBuildingsKey.Remove(T.id); St.GrewAt.Add(T.id, Now); St.GrewTile.Add(T.id, FIntPoint(E.x, E.y)); PostWorld(EWbWorldEventKind::HouseBuilt, T.id, W.Picture, FIntPoint(E.x, E.y), At); }     // rebuilt larger
				else if (E.kind == 4) { ++HousesBuilt; UWbAudio::Works(EWbWorldSound::HouseDone, At, T.id); St.GrewAt.Add(T.id, Now); St.GrewTile.Add(T.id, FIntPoint(E.x, E.y)); PostWorld(EWbWorldEventKind::HouseBuilt, T.id, W.Picture, FIntPoint(E.x, E.y), At); }
				else if (E.kind == 3)
				{
					St.TierAt.Add(T.id, Now);
					PostWorld(EWbWorldEventKind::TownTier, T.id, W.Picture, W.Centre, W.Anchor);
					PostNews(EWbNewsKind::TownGrew, W.Picture, FString::Printf(TEXT("%s is a %s now"), *W.Name, *W.TierName.ToLower()), W.Centre);
					if (NewsV.Num()) { NewsV[0].Town = T.id; }
				}
			}
			// its buildings by kind (counted again only when its houses or its sites change), and what it has gained
			{
				const int32 Key = W.Houses * 64 + W.Sites.Num();
				int32* Was = St.TownBuildingsKey.Find(T.id);
				if (!Was || *Was != Key)
				{
					St.TownBuildingsKey.Add(T.id, Key);
					static const TCHAR* const KindIds[8] = { TEXT("cottage"), TEXT("terrace"), TEXT("shop"), TEXT("inn"), TEXT("farm"), TEXT("church"), TEXT("town_hall"), TEXT("square") };
					int32 Counts[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
					for (int32 Y = FMath::Max(0, T.lo_y); Y <= FMath::Min(C.height() - 1, T.hi_y); ++Y)
					{
						for (int32 X = FMath::Max(0, T.lo_x); X <= FMath::Min(C.width() - 1, T.hi_x); ++X)
						{
							const wbg::Tile Tt = C.tile(X, Y);
							if (!Tt.house || Tt.town != T.id) { continue; }
							const wbg::House Hs = C.house(X, Y);
							if (!Hs.site && int32(Hs.kind) < 8) { ++Counts[int32(Hs.kind)]; }
						}
					}
					TArray<FWbTownBuilding>& Out = St.TownBuildings.FindOrAdd(T.id);
					Out.Reset();
					for (int32 K = 0; K < 8; ++K)
					{
						if (Counts[K] <= 0) { continue; }
						FWbTownBuilding Bd;
						Bd.Id = KindIds[K]; Bd.Picture = FName(*(FString(TEXT("house_")) + KindIds[K])); Bd.Count = Counts[K];
						Bd.bLandmark = K == 3 || K == 5 || K == 6 || K == 7;
						Out.Add(Bd);
					}
				}
				if (const TArray<FWbTownBuilding>* Bs = St.TownBuildings.Find(T.id)) { W.Buildings = *Bs; }
				for (const FWbTownBuilding& Bd : W.Buildings) { W.Landmarks += Bd.bLandmark ? Bd.Count : 0; }
				W.Built = G ? int32(G->built) : 0;
				W.Rebuilt = St.Rebuilt.FindRef(T.id);
				if (const double* A = St.RebuiltAt.Find(T.id)) { W.RebuiltAt = *A; }
			}
			if (const double* A = St.GrewAt.Find(T.id)) { W.GrewAt = *A; }
			if (const double* A = St.TierAt.Find(T.id)) { W.TierAt = *A; }
			if (const FIntPoint* P = St.GrewTile.Find(T.id)) { W.GrewTile = *P; }
			TownsV.Add(W);
		}
	}
	BuildSitesV.Reset();
	for (const FWbTown& T : TownsV) { BuildSitesV.Append(T.Sites); }
	// a station being placed: the houses it would reach, the town it would serve
	GhostHousesV = 0; GhostTownV = 0;
	if (bAge && Game->Tools().GetTool() == EWbTool::Station && !Game->Tools().IsRemove() && Game->GetChainDraw() && Game->GetChainDraw()->IsReachShown())
	{
		const FIntRect A = Game->GetChainDraw()->ReachArea;
		GhostHousesV = C.houses_in_reach(A.Min.X, A.Min.Y, A.Max.X - 1, A.Max.Y - 1, &GhostTownV);
		for (FWbTown& T : TownsV) { T.bLit = GhostHousesV > 0 && T.Id == GhostTownV; }
	}
	MaxWagonsV = C.max_wagons();
	MaxStationTilesV = int32(FMath::Min<int64>(C.max_station_tiles(), 100000));
	// a town-size deed: the town nearest to it now
	for (FWbNode& N : NodesV)
	{
		for (FWbDeed& D : N.Deeds)
		{
			if (D.Kind != EWbDeedKind::TownSize) { continue; }
			int32 Best = -1;
			for (const FWbTown& T : TownsV) { if (T.bServed && T.Houses > Best) { Best = T.Houses; D.Town = T.Id; } }
		}
	}

	// ---- passengers behind the people on platforms ----
	if (St.PlatformsMapRev != C.revision()) { St.PlatformsMapRev = C.revision(); St.PlatformTiles.Reset(); }     // a station built, grown or gone
	PlatformsV.Reset();
	const int32 Pg = GoodIndex(TEXT("passengers"));
	for (const FWbSite& S : SitesV)
	{
		if (S.Kind != EWbSiteKind::Station) { continue; }
		FWbPlatformPeople P;
		P.Station = S.Id; P.Town = S.Town; P.Waiting = S.Passengers; P.Cap = S.PassengerCap;
		TArray<FIntPoint>* Tiles = St.PlatformTiles.Find(S.Id);
		if (!Tiles)
		{
			Tiles = &St.PlatformTiles.Add(S.Id);
			for (const wbg::PlatformView& V : C.station_view(S.Id).tiles) { Tiles->Add(FIntPoint(V.x, V.y)); }
		}
		P.Tiles = *Tiles;
		for (const FWbLoadingAt& A : LoadingV) { if (A.Station == S.Id && A.Good == Pg) { P.Train = A.Train; (A.bLoading ? P.bBoarding : P.bAlighting) = true; } }
		for (int32 I = GoodsEventsV.Num() - 1; I >= 0 && Now - GoodsEventsV[I].At < 8.0; --I)
		{
			const FWbGoodsEvent& E = GoodsEventsV[I];
			if (E.Station == S.Id && E.Kind == EWbGoodsEventKind::Alighted) { P.JustAlighted += E.Count; P.ChangedAt = FMath::Max(P.ChangedAt, E.At); }
		}
		PlatformsV.Add(P);
	}

	// ---- the age ----
	// step 3: the ages the game has (the first and the second), the one being played from the core's age number
	if (AgesV.Num() == 0)
	{
		static const TCHAR* Names[6] = { TEXT("The first age"), TEXT("The second age"), TEXT("The third age"), TEXT("The fourth age"), TEXT("The fifth age"), TEXT("The sixth age") };
		for (int32 I = 0; I < 6; ++I)
		{
			FWbAge A;
			A.Index = I; A.Id = FName(*FString::Printf(TEXT("age_%d"), I + 1)); A.Picture = A.Id; A.Name = Names[I];
			AgesV.Add(A);
		}
	}
	{
		const int32 Number = bAge ? FMath::Clamp(C.age_number(), 1, 6) : 1;
		AgeV = Number - 1;
		int32 MaxAge = 0;
		for (const FWbNode& N : NodesV) { if (N.State != EWbNodeState::Later || N.bGate) { MaxAge = FMath::Max(MaxAge, N.Age); } }
		for (FWbAge& A : AgesV)
		{
			A.bCurrent = A.Index == AgeV;
			A.bInGame = A.Index <= FMath::Max(AgeV, MaxAge);
			A.NodesOpen = 0; A.NodesTotal = 0; A.Gate = -1;
			for (const FWbNode& N : NodesV)
			{
				if (N.Age != A.Index || (N.State == EWbNodeState::Later && !N.bGate)) { continue; }
				++A.NodesTotal; A.NodesOpen += N.State == EWbNodeState::Open ? 1 : 0;
				if (N.bGate) { A.Gate = N.Index; }
			}
			const bool bWas = A.bDone;
			A.bDone = bAge && (A.Index < AgeV || (A.Index == AgeV && C.present_age_closed()));     // (age_closed speaks of the first age's gate for ever)
			if (A.bDone && !bWas && St.bPrimed && A.Index >= AgeV - 1 && AgeSeenNumber > 0)
			{
				A.DoneAt = Now; bAgeEvent = true; ++GateEvents;
				const FName Next(*FString::Printf(TEXT("age_%d"), A.Index + 2));
				PostWorld(EWbWorldEventKind::GateOpened, uint32(FMath::Max(0, A.Gate)), Next, FIntPoint(-1, -1), Focus);
				PostNews(EWbNewsKind::AgeDone, Next, FString::Printf(TEXT("%s is done"), *A.Name), FIntPoint(-1, -1));
			}
		}
		bAgeDone = AgesV[AgeV].bDone || AgeV > 0;     // an age's gate has opened in this game (since s3-core-c the first gate turns the age at once)
		AgeSeenNumber = Number;
	}
	// a node that opened: the world's event (the gate's own is bigger, above)
	for (const FWbNode& N : NodesV)
	{
		if (N.State != EWbNodeState::Open || St.NodeOpenWas.Contains(N.Id)) { continue; }
		St.NodeOpenWas.Add(N.Id);
		if (St.bPrimed && !N.bGate) { PostWorld(EWbWorldEventKind::NodeOpened, uint32(N.Index), N.Picture, FIntPoint(-1, -1), Focus); }
	}

	// ---- a works that lacks an input for a while: one icon ----
	{
		const FWbSite* Starved = nullptr;
		for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Works && S.Stall == uint8(EWbStall::LacksInput) && S.Lacks.Num()) { Starved = &S; } }
		if (!Starved) { St.StarvedSince = -1.0; }
		else if (St.StarvedSince < 0.0) { St.StarvedSince = Now; }
		else if (St.StarvedSince > 0.0 && Now - St.StarvedSince > FWbTune::Get().F(TEXT("news.starved_after_s"), 90.0f))
		{
			St.StarvedSince = 0.0;     // said once until it works again
			const FWbGood* Gd = Good(Starved->Lacks[0]);
			PostNews(EWbNewsKind::WorksStarved, Starved->Picture, FString::Printf(TEXT("%s needs %s"), *Starved->Name, Gd ? *Gd->Name.ToLower() : TEXT("goods")),
				FIntPoint((Starved->Tiles.Min.X + Starved->Tiles.Max.X) / 2, (Starved->Tiles.Min.Y + Starved->Tiles.Max.Y) / 2));
			if (NewsV.Num()) { NewsV[0].Good = Starved->Lacks[0]; }
		}
	}

	// ---- a deed that counts by itself: how fast it went lately, and how long it takes at that rate (playtest 2b finding
	// 7: the goal card's small clock; a second pit visibly halves it). Measured here from the count's own history in game
	// ticks (30 a second at normal speed), over the last three minutes of play; a count that went back starts again.
	{
		const uint64 Tk = C.tick();
		const int64 Every = 90, Window = int64(FMath::Max(600.0f, FWbTune::Get().F(TEXT("guide.rate_window_s"), 180.0f) * 30.0f));
		const bool bSample = Tk < St.DeedSampledAt || Tk >= St.DeedSampledAt + uint64(Every);
		if (bSample) { St.DeedSampledAt = Tk; }
		for (FWbNode& N : NodesV)
		{
			for (int32 I = 0; I < N.Deeds.Num(); ++I)
			{
				FWbDeed& D = N.Deeds[I];
				D.bCounts = D.Kind == EWbDeedKind::Made || D.Kind == EWbDeedKind::Delivered || D.Kind == EWbDeedKind::Loaded
					|| D.Kind == EWbDeedKind::PassengersCarried || D.Kind == EWbDeedKind::TownSize;
				if (!D.bCounts || N.State == EWbNodeState::Later) { continue; }
				if (D.bDone || D.Have >= D.Need) { D.MinutesLeft = 0.0f; continue; }
				TArray<TPair<int64, int64>>& H = St.DeedHist.FindOrAdd(N.Index * 16 + I);
				if (H.Num() && (int64(Tk) < H.Last().Key || D.Have < H.Last().Value)) { H.Reset(); }      // a load, a new map
				if (bSample || H.Num() == 0) { H.Add(TPair<int64, int64>(int64(Tk), int64(D.Have))); }
				while (H.Num() > 2 && H[1].Key <= int64(Tk) - Window) { H.RemoveAt(0); }
				const int64 Span = int64(Tk) - H[0].Key;
				if (Span < 900) { continue; }     // half a minute at least before a rate is said
				const double PerTick = double(int64(D.Have) - H[0].Value) / double(Span);
				D.PerMinute = float(PerTick * 1800.0);
				D.MinutesLeft = PerTick > 0.0 ? float(double(D.Need - D.Have) / PerTick / 1800.0) : -1.0f;
			}
		}
	}

	FillTroubles();  // n5-first: trains that cannot do their job (WbChainFirst.cpp)
	{
		const double G0 = FPlatformTime::Seconds();
		FillGuide();
		MapWorksLead();     // s3b-game-c1: on a works map, the map's works instead of founding one
		// s3b-game-c (the blind tester: a station built off the place flashed red, then nothing followed): while that
		// station stands and the guide still asks for the station it missed, Undo is the lead
		if (Game && Game->MissStation.X >= 0 && FWbTune::Get().F(TEXT("guide.undo_lead"), 0.0f) > 0.5f && (GuideV.Step == FName(TEXT("serve_camp")) || GuideV.Step == FName(TEXT("serve_works"))))     // (off until it has had its run)
		{
			if (Game->Core().station_at(Game->MissStation.X, Game->MissStation.Y))
			{
				GuideV.Step = TEXT("undo_station"); GuideV.Button = TEXT("undo"); GuideV.Tile = NAME_None; GuideV.Glow.Reset(); GuideV.Glow.Add(TEXT("undo"));
				GuideV.CmdKind = 0; GuideV.CmdGhost = NAME_None;
			}
			else { Game->MissStation = FIntPoint(-1, -1); }
		}
		LetGo();        // 3b: lead, then let go
		GuardPay();     // 3b: never a dead end
		{
			// s3b-game-c (the blind tester: a node opened by itself while he waited and nothing said so): the research
			// button pinned once, for a while or until the research screen is opened; only over a wait (a lead with a
			// button of its own goes on)
			int32 OpenN = 0;
			for (const FWbNode& N : NodesV) { OpenN += N.State == EWbNodeState::Open ? 1 : 0; }
			const double Tn = FPlatformTime::Seconds();
			if (OpenSeenV >= 0 && OpenN > OpenSeenV) { ResearchPinUntilV = Tn + FWbTune::Get().F(TEXT("guide.research_pin_s"), 15.0f); }
			OpenSeenV = OpenN;
			if (bResearchOpen) { ResearchPinUntilV = 0.0; }
			const bool bWait = GuideV.Step == FName(TEXT("first_wait")) || GuideV.Step == FName(TEXT("wait_goods")) || GuideV.Step == FName(TEXT("copy_waits")) || (GuideV.Button.IsNone() && GuideV.Glow.Num() == 0 && GuideV.Rings.Num() == 0);
			if (Tn < ResearchPinUntilV && bWait && !GuideV.Step.IsNone()) { GuideV.Button = TEXT("research_open"); PulseV = GuideV.Button; }
		}
		// step 3 round 2 (the newcomer's finding 4): the glow never flips between two buttons from one second to the
		// next: a new step is shown once it has held for guide.steady_s, at once after the player built or bought
		{
			// a command, or a panel opened or shut; or the research moved on (a node opened, another chosen, the age
			// turned): a real change of the goal, never a flicker
			int32 Open = 0;
			for (const FWbNode& Nn : NodesV) { Open += Nn.State == EWbNodeState::Open ? 1 : 0; }
			for (const TPair<uint32, FWbTrainTrouble>& Kv : TroublesV) { Open += Kv.Value.bShown ? 1000 : 0; }     // (a train in trouble is told at once)
			const uint32 Ex = uint32(Game->ExecSerial) + uint32(Game->Panel) * 7919u + uint32(Game->PanelId) * 31u + uint32(Open) * 104729u + uint32(SelectedV) * 15485863u + uint32(AgeV) * 179424673u + (bFirstDone ? 1u : 0u) * 2654435761u + (bBrickDone ? 1u : 0u) * 40503u + (bSteelDone ? 1u : 0u) * 69069u;     // (a chain done: the first planks, bricks, steel)
			if (GuideV.Step != St.ShownGuide.Step || GuideV.Button != St.ShownGuide.Button)
			{
				if (GuideV.Step != St.CandStep || GuideV.Button != St.CandButton) { St.CandStep = GuideV.Step; St.CandButton = GuideV.Button; St.CandSince = Now; }
				const bool bAccept = Ex != St.ShownExec || Now - St.CandSince >= FWbTune::Get().F(TEXT("guide.steady_s"), 0.6f) || St.ShownGuide.Step.IsNone();
				if (bAccept) { St.ShownGuide = GuideV; St.ShownExec = Ex; }
				else { GuideV = St.ShownGuide; }
			}
			else { St.ShownGuide = GuideV; St.ShownExec = Ex; }
		}
		const double Gms = (FPlatformTime::Seconds() - G0) * 1000.0;
		if (Gms > 6.0) { UE_LOG(LogWb, Display, TEXT("LogWb: a slow guide: %.1f ms (%s)"), Gms, *GuideV.Step.ToString()); }     // step 3: measuring
	}
	if (GuideV.Step != St.StepWas)
	{
		St.StepWas = GuideV.Step; St.StepSince = Now;
		UE_LOG(LogWb, Display, TEXT("LogWb: guide: %s (button %s, tile %s, %d rings)"), *GuideV.Step.ToString(), *GuideV.Button.ToString(), *GuideV.Tile.ToString(), GuideV.Rings.Num());
	}
	GuideV.Since = St.StepSince;
	// never nagging: after three minutes with no answer the step goes quiet until it changes
	// n5-first: never while the first chain is not complete, nor while a train cannot do its job
	// step 3 round 2 (the newcomer's finding 3): never while one deed of the goal is left: the guide points at its cure
	// until it holds, and the goal card glows that deed
	int32 OpenDeeds = 0;
	if (const FWbNode* Sn = SelectedNode()) { for (const FWbDeed& Dd : Sn->Deeds) { OpenDeeds += Dd.bDone ? 0 : 1; } }
	GuideV.bOneLeft = OpenDeeds == 1;
	GuideV.bQuiet = !GuideV.Step.IsNone() && !GuideV.bFirst && GuideV.Train == 0 && !GuideV.bOneLeft && Now - St.StepSince > FWbTune::Get().F(TEXT("guide.quiet_after_s"), 180.0f);
	if (GuideV.bQuiet) { PulseV = NAME_None; }
	// s3c: the guide becomes a log (the player after M16): its knowledge feeds the log's lines (WbChainLog.cpp); its leads are
	// taken off what the screen sees, unless guide.leads is set (1: the old leading guide)
	GuideFullV = GuideV;
	UpdateLog();
	if (FWbTune::Get().F(TEXT("guide.leads"), 0.0f) < 0.5f) { StripLeads(GuideV); PulseV = NAME_None; ShortGoodV = -1; }

	St.bPrimed = true;
}

void FWbChain::LetGo()
{
	// 3b (M14: "it plays itself"): the first line is shown act by act (ghosts, pins); the second only at its two ends
	// (pins on the places, no ghost, the player finds his own way); from the third the goal row alone. The lines are
	// counted by the trains that run between two stations.
	FWbGuide& Gd = GuideV;
	if (!Game) { return; }
	// s4a-game-c: the turn's oil lead is a new age's first station: shown as the first line's are (ghost, pin, also with
	// the tool in hand), never let go of while it holds
	if (bOilLeadV) { Gd.LineNo = 1; return; }
	const wbg::Core& C = Game->Core();
	// s3b-game-c1 (the blind tester: after the first line's copy the second camp's lead showed no pin): a line is its
	// stations, not its trains; a second train on the first line is still the first line
	TSet<FString> LineKeys;
	for (const wbg::TrainInfo& I : C.train_infos())
	{
		if (!I.has_engine) { continue; }
		TArray<uint32> Sts;
		for (const wbg::Order& O : C.orders(I.id)) { if (O.kind == wbg::OrderKind::Station && O.target) { Sts.AddUnique(O.target); } }
		if (Sts.Num() < 2) { continue; }
		Sts.Sort();
		FString K; for (uint32 X : Sts) { K += FString::Printf(TEXT("%u,"), X); }
		LineKeys.Add(K);
	}
	const int32 Lines = LineKeys.Num();
	Gd.LineNo = !bFirstDone && Lines == 0 ? 1 : Lines <= 1 ? 2 : 3;
	if (Gd.LineNo >= 2)
	{
		// no ghost of a station, a line or a depot after the first line (a works' ghost stays: placing it is one act of
		// the tool, and with works on the map it goes)
		Gd.HidKind = Gd.CmdKind; Gd.HidX = Gd.CmdX; Gd.HidY = Gd.CmdY; Gd.HidX1 = Gd.CmdX1; Gd.HidY1 = Gd.CmdY1; Gd.HidDir = Gd.CmdDir; Gd.HidPiece = Gd.CmdPiece;
		Gd.HidHint = Gd.HintCmds;
		Gd.CmdKind = 0; Gd.CmdGhost = NAME_None; Gd.CmdTiles = FIntRect();
		Gd.bHintLine = false; Gd.HintCmds.Reset();
	}
}

void FWbChain::WaitingCopy(FWbGuide& Gd)
{
	// s3b-game-c1 (the blind tester, run r7: "Meer treinen, meer planken" pinned Clone, the copy was bought for 120
	// planks, and no second train ever showed: the copy stood in its depot, unstarted, and the guide went on;
	// copy button did nothing" a second time). A train with its orders standing in a depot is the guide's until it runs:
	// on a line another train already runs, unsignalled, the signals first (the helper on that line; while Signalling
	// is still shut, the copy waits, pinned in its depot); then into the depot to its Start. Only then the next goal.
	if (!Game) { return; }
	const wbg::Core& C = Game->Core();
	const std::vector<wbg::TrainInfo> Infos = C.train_infos();
	auto StationsOf = [&C](uint32 Id) { TArray<uint32> Out; for (const wbg::Order& O : C.orders(Id)) { if (O.kind == wbg::OrderKind::Station && O.target) { Out.AddUnique(O.target); } } return Out; };
	// s3b-game-c (the second blind tester: "Stuur de kopie uit" over the third age's pin, a train waiting in a depot of a
	// grown game): only the copy the guide itself led the player to buy for the first goal, never any train in a depot
	if (!GuidedCopyV) { return; }
	const wbg::TrainInfo* Copy = nullptr;
	for (const wbg::TrainInfo& I : Infos) { if (I.id == GuidedCopyV && I.has_engine) { Copy = &I; } }
	if (!Copy || !(Copy->depot && Copy->stopped) || StationsOf(Copy->id).Num() < 2) { if (!Copy || !Copy->stopped) { GuidedCopyV = 0; } return; }
	const TArray<uint32> Mine = StationsOf(Copy->id);
	bool bShared = false;
	for (const wbg::TrainInfo& I : Infos)
	{
		if (I.id == Copy->id || !I.has_engine || I.depot) { continue; }
		for (uint32 X : StationsOf(I.id)) { bShared |= Mine.Contains(X); }
	}
	// the line's box: its stations and a margin; any signal in it counts as the line signalled
	FIntRect Box(INT32_MAX, INT32_MAX, INT32_MIN, INT32_MIN);
	FVector2D Mid(0, 0); int32 Nm = 0;
	for (uint32 X : Mine)
	{
		FIntRect R;
		for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Station && S.Id == X) { R = S.Tiles; } }
		if (R.Width() <= 0) { continue; }
		Box.Min.X = FMath::Min(Box.Min.X, R.Min.X); Box.Min.Y = FMath::Min(Box.Min.Y, R.Min.Y); Box.Max.X = FMath::Max(Box.Max.X, R.Max.X); Box.Max.Y = FMath::Max(Box.Max.Y, R.Max.Y);
		Mid += FVector2D((R.Min.X + R.Max.X) * 0.5, (R.Min.Y + R.Max.Y) * 0.5); ++Nm;
	}
	bool bSignalled = false;
	if (Nm > 0)
	{
		Mid /= double(Nm);
		const FIntRect Bx(Box.Min - FIntPoint(3, 3), Box.Max + FIntPoint(3, 3));
		for (int32 Y = Bx.Min.Y; Y < Bx.Max.Y && !bSignalled && (Bx.Max.Y - Bx.Min.Y) < 80; ++Y) { for (int32 X = Bx.Min.X; X < Bx.Max.X && !bSignalled && (Bx.Max.X - Bx.Min.X) < 80; ++X) { bSignalled = !C.signals_on(X, Y).empty(); } }
	}
	Gd.Train = Copy->id;
	auto DepotPin = [&]()
	{
		for (const wbg::DepotView& Dv : C.depots())
		{
			if (Dv.id != Copy->depot) { continue; }
			FWbGuideRing R; R.Kind = TEXT("depot"); R.Picture = TEXT("pic_depot"); R.Id = Dv.id; R.Tiles = FIntRect(Dv.x, Dv.y, Dv.x + 1, Dv.y + 1);
			R.World = Wb::ToUE(Dv.x + 0.5, Dv.y + 0.5, Game->GetLand() ? Game->GetLand()->SurfaceLevel(Dv.x + 0.5, Dv.y + 0.5) : 0.0);
			Gd.Rings.Add(R);
			Gd.GoTo = R.World; Gd.bGoTo = true;
		}
	};
	if (bShared && !bSignalled)
	{
		if (Lock(TEXT("tool_signal")).bLocked) { Gd.Step = TEXT("copy_waits"); DepotPin(); return; }
		// the helper on that line: a track tile of it near the middle between its stations, pinned
		FIntPoint Best(-1, -1); double BestD = 1e30;
		for (int32 Y = int32(Mid.Y) - 12; Y <= int32(Mid.Y) + 12; ++Y)
		{
			for (int32 X = int32(Mid.X) - 12; X <= int32(Mid.X) + 12; ++X)
			{
				if (X < 0 || Y < 0 || X >= C.width() || Y >= C.height()) { continue; }
				const wbg::Tile T = C.tile(X, Y);
				if ((T.pieces & 0x3F) == 0 || T.station || T.depot) { continue; }
				const double D = FVector2D::DistSquared(FVector2D(X + 0.5, Y + 0.5), Mid);
				if (D < BestD) { BestD = D; Best = FIntPoint(X, Y); }
			}
		}
		Gd.Step = TEXT("signal_line"); Gd.Button = TEXT("tool_signal"); Gd.Tile = TEXT("sig_suggest");
		if (Best.X >= 0)
		{
			FWbGuideRing R; R.Kind = TEXT("track"); R.Picture = TEXT("pic_suggest"); R.Tiles = FIntRect(Best, Best + FIntPoint(1, 1));
			R.World = Wb::ToUE(Best.X + 0.5, Best.Y + 0.5, Game->GetLand() ? Game->GetLand()->SurfaceLevel(Best.X + 0.5, Best.Y + 0.5) : 0.0);
			Gd.Rings.Add(R);
			Gd.GoTo = R.World; Gd.bGoTo = true;
		}
		return;
	}
	// into the depot to its Start
	Gd.Step = TEXT("start_copy");
	Gd.Glow.Add(TEXT("depot_go")); Gd.Glow.Add(TEXT("train_go"));
	if (Game->Panel != EWbPanel::Depot) { DepotPin(); }
}

void FWbChain::MapWorksLead()
{
	// s3b-game-c1 (the blind tester, the ready save at its gate: after the turn the guide pinned the Works button, a
	// founded works for 400 planks, while two brickworks had come onto the map): on a works map every "place a works"
	// lead becomes "serve the map's works": the pin on the nearest works of that kind (the one the turn's glide ends on),
	// the Station tool lit. Founding is never a lead; it is the player's own choice once its node is open. Only a kind
	// the map has none of keeps its place lead (rule 25: Founding counts as open for it).
	FWbGuide& Gd = GuideV;
	if (!Game || bSandbox || Gd.Step.IsNone() || !Game->Core().works_map()) { return; }
	const FString St = Gd.Step.ToString();
	if (!St.StartsWith(TEXT("place_"))) { return; }
	int32 Kind = -1;
	const FString Tl = Gd.Tile.ToString();
	if (Tl.StartsWith(TEXT("works_kind_"))) { Kind = FCString::Atoi(*Tl.RightChop(11)); }
	if (Kind < 0 && Gd.bGhost) { for (const FWbWorksKind& K : WorksKindsV) { if (int32(K.CoreKind) == Gd.GhostKind) { Kind = K.Index; } } }
	if (Kind < 0)
	{
		const FString Id = St.RightChop(6);     // place_brickworks: brickworks
		for (const FWbWorksKind& K : WorksKindsV) { if (K.Id == Id) { Kind = K.Index; } }
	}
	const FVector Focus = Game->GetRig() ? Game->GetRig()->Target().Focus : FVector::ZeroVector;
	const FWbSite* Best = nullptr;
	double BestD = 1e30;
	for (const FWbSite& S : SitesV)
	{
		if (S.Kind != EWbSiteKind::Works || (WorksKindsV.IsValidIndex(Kind) ? S.WorksKind != Kind : S.KindId != FName(*St.RightChop(6)))) { continue; }
		const double D = FVector::DistSquared2D(S.Anchor, Focus) + (S.bServed ? 1e14 : 0.0);     // one nobody serves first
		if (D < BestD) { BestD = D; Best = &S; }
	}
	if (!Best) { UE_LOG(LogWb, Display, TEXT("LogWb: guide: %s on a works map: no works of that kind on the map (kind %d)"), *St, Kind); return; }
	UE_LOG(LogWb, Display, TEXT("LogWb: guide: %s on a works map: the map's %s instead"), *St, *Best->KindId.ToString());
	Gd.Step = TEXT("serve_works");
	Gd.Button = Best->bServed ? FName(NAME_None) : FName(TEXT("tool_station"));
	Gd.Tile = NAME_None;
	Gd.Glow.Reset();
	Gd.bGhost = false; Gd.GhostKind = 0;
	Gd.CmdKind = 0; Gd.CmdGhost = NAME_None; Gd.HintCmds.Reset(); Gd.bHintLine = false;
	Gd.Rings.Reset();
	FWbGuideRing R;
	R.Kind = TEXT("works"); R.Picture = Best->Picture; R.Id = Best->Id; R.Tiles = Best->Tiles;
	R.World = Best->Anchor; R.World.Z -= 2000.0;
	R.RadiusUU = float(FMath::Max(Best->Tiles.Width(), Best->Tiles.Height()) * Wb::TileUU * 0.75);
	Gd.Rings.Add(R);
	Gd.GoTo = Best->Anchor; Gd.bGoTo = true;
}

void FWbChain::GuardPay()
{
	// 3b (never a dead end; M14: Clone glowed and was refused fourteen times for 100 timber of 120): the click the lead
	// asks for is asked of the core first. Short of goods: the lead becomes the wait. Nothing glows that would be
	// refused; the control it would light carries the good's picture and the count filling; the good's well on the tray
	// pulses; the glow comes back by itself once the stock can pay.
	FWbGuide& Gd = GuideV;
	Gd.PayGood = -1; Gd.PayHave = Gd.PayNeed = 0; Gd.PayFor = NAME_None; Gd.PayStep = NAME_None;
	if (!Game || Gd.Step.IsNone() || bSandbox) { return; }
	const wbg::Core& C = Game->Core();
	const std::vector<wbg::DepotView> Ds = C.depots();
	auto DepotFor = [&]() -> uint32
	{
		if (Game->Panel == EWbPanel::Depot) { return Game->PanelId; }
		for (const FWbGuideRing& R : Gd.Rings) { if (R.Kind == FName(TEXT("depot"))) { return R.Id; } }
		if (Gd.Train) { const wbg::TrainInfo T = C.train(Gd.Train); if (T.depot) { return T.depot; } }
		return Ds.empty() ? 0u : Ds[0].id;
	};
	wbg::Cmd Cm;
	FName For;
	auto Consider = [&](const FName& G)
	{
		const FString S = G.ToString();
		if (S.StartsWith(TEXT("buy_")))
		{
			Cm = wbg::Cmd(); Cm.kind = wbg::CmdKind::BuyVehicle; Cm.id = DepotFor(); Cm.target = uint32(FCString::Atoi(*S.RightChop(4))); For = G;
		}
		else if (S == TEXT("train_clone") || S == TEXT("depot_clone"))
		{
			const uint32 Tr = S == TEXT("depot_clone") && Game->Panel == EWbPanel::Depot ? Game->DepotSel : Gd.Train ? Gd.Train : (Game->Panel == EWbPanel::Train ? Game->PanelId : 0u);
			if (!Tr) { return; }
			Cm = wbg::Cmd(); Cm.kind = wbg::CmdKind::CloneTrain; Cm.id = Tr; Cm.target = 0;
			if (!C.train(Tr).depot)
			{
				for (const wbg::Order& O : C.orders(Tr)) { if (O.kind == wbg::OrderKind::Depot && !Cm.target) { Cm.target = O.target; } }
				if (!Cm.target && !Ds.empty()) { Cm.target = Ds[0].id; }
			}
			For = G;
		}
	};
	for (const FName& G : Gd.Glow) { Consider(G); }
	if (For.IsNone() && !Gd.Tile.IsNone()) { Consider(Gd.Tile); }
	if (For.IsNone() && Gd.CmdKind != 0)
	{
		Cm = wbg::Cmd(); Cm.kind = wbg::CmdKind(Gd.CmdKind); Cm.x = Gd.CmdX; Cm.y = Gd.CmdY; Cm.x1 = Gd.CmdX1; Cm.y1 = Gd.CmdY1; Cm.dir = uint8(Gd.CmdDir); Cm.piece = uint8(Gd.CmdPiece);
		For = Gd.Button.IsNone() ? FName(TEXT("ghost")) : Gd.Button;
	}
	if (For.IsNone() && Gd.HintCmds.Num() > 0)
	{
		const FWbGuideCmd& H0 = Gd.HintCmds[0];
		Cm = wbg::Cmd(); Cm.kind = wbg::CmdKind(H0.Kind); Cm.x = H0.X; Cm.y = H0.Y; Cm.x1 = H0.X1; Cm.y1 = H0.Y1; Cm.piece = uint8(H0.Piece);
		For = Gd.Button.IsNone() ? FName(TEXT("hint")) : Gd.Button;
	}
	if (For.IsNone() && Gd.bGhost)
	{
		Cm = wbg::Cmd(); Cm.kind = wbg::CmdKind::PlaceWorks; Cm.x = Gd.GhostX; Cm.y = Gd.GhostY; Cm.dir = uint8(Gd.GhostTurn); Cm.target = uint32(Gd.GhostKind);
		For = Gd.Tile.IsNone() ? Gd.Button : Gd.Tile;
	}
	if (For.IsNone()) { return; }
	const wbg::Result R = C.test(Cm);
	if (R.ok || R.missing.empty()) { return; }
	const wbg::GoodShort& M = R.missing[0];
	Gd.PayGood = int32(M.good); Gd.PayHave = M.have; Gd.PayNeed = M.need; Gd.PayFor = For; Gd.PayStep = Gd.Step;
	Gd.Step = TEXT("wait_goods");
	Gd.Glow.Remove(For);
	// s3b-game-c1 (the blind tester: the Works button pinned while its menu held only a works the stock could not pay):
	// a wait pins nothing but the good's well; the button that opens the control's menu goes dark with it
	if (Gd.Tile == For || Gd.Tile.ToString().StartsWith(TEXT("works_kind_"))) { Gd.Tile = NAME_None; }
	if (Gd.Button == For || Gd.Button == FName(TEXT("tool_works"))) { Gd.Button = NAME_None; }
	Gd.bGhost = false;
	// s3b-game-c (the blind tester: three pins at once during the wait, the well, a station's name, the Trains button):
	// one lead, one pin: the wait's pin is the good's well alone (the control keeps its count, unlit)
	Gd.Button = NAME_None; Gd.Rings.Reset(); Gd.Glow.Reset(); Gd.CmdKind = 0; Gd.CmdGhost = NAME_None; Gd.HintCmds.Reset(); Gd.bHintLine = false;
	if (const FWbGood* Gg = Good(Gd.PayGood)) { Gd.Good = Gg->Picture; }
	ShortGoodV = Gd.PayGood;
	PulseV = Gd.Button;
}

bool FWbChain::ActionAge(const FString& Id)
{
	if (!Game) { return false; }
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

// ------------------------------------------------------------------------------------------------ the guide

void FWbChain::FillGuide()
{
	// Show, don't tell, past the first timber: one thing at a time. The pulse (FillPulse, step 2a's) says which bar
	// button the first chain needs; here it is carried on into the age: what the selected node's next deed needs (a
	// second camp, a town to link, a coal pit, the ironworks' missing input), with a ring in the world round the thing
	// it is about.
	FWbGuide Gd;
	ShortGoodV = -1;     // step 3 round 2: set again by the step that lacks a good
	Gd.Node = SelectedV;
	if (!Game || bSandbox) { PulseV = NAME_None; GuideV = Gd; return; }
	// n5-first: the first chain led by the hand, and a train's cure, before everything else (WbChainFirst.cpp)
	FillFirst(Gd);
	// s4a-game-c: the third age's turn lead owns the card whole until the player acts (WbChainScript3.cpp)
	bOilLeadV = TurnOilLead(Gd);
	if (bOilLeadV) { PulseV = Gd.Button; GuideV = Gd; return; }
	// s3b-game-c1: a copy standing in its depot comes before the next goal (and before another copy, or the wait);
	// s4a-game-c: only the copy of the first goal, in the first age (never a train standing in a depot of a grown game)
	if (AgeV == 0 && (Gd.Step.IsNone() || Gd.Step == FName(TEXT("second_train")) || Gd.Step == FName(TEXT("first_wait"))))
	{
		FWbGuide Wc = Gd;
		Wc.Step = NAME_None; Wc.Button = NAME_None; Wc.Tile = NAME_None; Wc.Glow.Reset(); Wc.Rings.Reset();
		Wc.CmdKind = 0; Wc.CmdGhost = NAME_None; Wc.bGhost = false; Wc.HintCmds.Reset(); Wc.bHintLine = false; Wc.bGoTo = false;
		WaitingCopy(Wc);
		if (!Wc.Step.IsNone()) { Gd = Wc; }
	}
	if (!Gd.Step.IsNone())
	{
		if (Gd.Rings.Num() > 2) { Gd.Rings.SetNum(2); }
		PulseV = Gd.Button;
		GuideV = Gd;
		return;
	}
	const wbg::Core& C = Game->Core();
	const FVector Focus = Game->GetRig() ? Game->GetRig()->Target().Focus : FVector::ZeroVector;
	auto Ring = [&Gd](const FWbSite& S, const TCHAR* Kind)
	{
		FWbGuideRing R;
		R.Kind = Kind; R.Picture = S.Picture; R.Id = S.Id; R.Tiles = S.Tiles;
		// playtest 2b finding 12: the ring hugs the place, never a wide extent (a 2a save's camp, a footprint not read):
		// at most five tiles across, round the footprint's middle
		if (R.Tiles.Width() <= 0 || R.Tiles.Height() <= 0 || R.Tiles.Width() > 5 || R.Tiles.Height() > 5)
		{
			const FIntPoint Mc = R.Tiles.Width() > 0 && R.Tiles.Height() > 0 ? FIntPoint((R.Tiles.Min.X + R.Tiles.Max.X) / 2, (R.Tiles.Min.Y + R.Tiles.Max.Y) / 2)
				: FIntPoint(FMath::FloorToInt(S.Anchor.X / Wb::TileUU), FMath::FloorToInt(-S.Anchor.Y / Wb::TileUU));
			R.Tiles = FIntRect(Mc.X - 2, Mc.Y - 2, Mc.X + 3, Mc.Y + 3);
		}
		R.World = S.Anchor; R.World.Z -= S.Kind == EWbSiteKind::Works ? 2000.0 : 900.0;
		R.RadiusUU = float(FMath::Max(S.Tiles.Width(), S.Tiles.Height()) * Wb::TileUU * 0.75);
		Gd.Rings.Add(R);
	};
	auto TownRing = [&Gd, this](const FWbTown& T)
	{
		FWbGuideRing R;
		// playtest 2b finding 12: round the town's middle, three or five tiles across (its label in it), never its whole
		// extent (on a 2a save that was an arc across a third of the screen)
		const int32 Rt = T.Tiles.Width() > 0 && T.Tiles.Height() > 0 && T.Tiles.Contains(T.Centre) ? FMath::Clamp(FMath::Max(T.Tiles.Width(), T.Tiles.Height()) / 6, 1, 2) : 2;
		R.Kind = TEXT("town"); R.Picture = T.Picture; R.Id = T.Id; R.Tiles = FIntRect(T.Centre.X - Rt, T.Centre.Y - Rt, T.Centre.X + Rt + 1, T.Centre.Y + Rt + 1);
		R.World = FWbAgeImpl::TileWorld(Game, T.Centre.X + 0.5, T.Centre.Y + 0.5);
		R.RadiusUU = float(FMath::Clamp(FMath::Max(T.Tiles.Width(), T.Tiles.Height()) * 0.5, 2.0, 6.0) * Wb::TileUU);
		Gd.Rings.Add(R);
	};
	auto Nearest = [&](TFunctionRef<bool(const FWbSite&)> Want) -> const FWbSite*
	{
		const FWbSite* Best = nullptr; double Bd = 1e30;
		for (const FWbSite& S : SitesV) { if (Want(S)) { const double D = FVector::DistSquared2D(S.Anchor, Focus); if (D < Bd) { Bd = D; Best = &S; } } }
		return Best;
	};
	auto NearestTown = [&](TFunctionRef<bool(const FWbTown&)> Want) -> const FWbTown*
	{
		const FWbTown* Best = nullptr; double Bd = 1e30;
		for (const FWbTown& T : TownsV) { if (Want(T)) { const double D = FVector::DistSquared2D(T.Anchor, Focus); if (D < Bd) { Bd = D; Best = &T; } } }
		return Best;
	};
	const std::vector<wbg::DepotView> Ds = C.depots();
	const FName OpenDepot = Ds.empty() ? FName(TEXT("tool_depot")) : FName(*FString::Printf(TEXT("open_depot_%u"), Ds[0].id));
	auto DepotRing = [&]()
	{
		if (Ds.empty()) { return; }
		FWbGuideRing R;
		R.Kind = TEXT("depot"); R.Picture = TEXT("depot"); R.Id = Ds[0].id; R.Tiles = FIntRect(Ds[0].x, Ds[0].y, Ds[0].x + 1, Ds[0].y + 1);
		R.World = FWbAgeImpl::TileWorld(Game, Ds[0].x + 0.5, Ds[0].y + 0.5); R.RadiusUU = 1100.0f;
		Gd.Rings.Add(R);
	};
	// a train that carries a good (a wagon of a kind that takes it), anywhere
	const std::vector<wbg::TrainInfo> Infos = C.train_infos();
	auto HasWagonFor = [&](int32 G)
	{
		for (const wbg::TrainInfo& I : Infos)
		{
			if (!I.has_engine) { continue; }
			for (wbg::VehicleKind K : I.vehicles) { uint8 Cg = 0; int32 Cap = 0; if (C.vehicle_carries_now(K, Cg, Cap) && int32(Cg) == G) { return true; } }
		}
		return false;
	};	// step 3 round 2 (the newcomer's finding 3): another train wanted: its cure, for the age's step and a node's deed alike
	auto MoreTrains = [&](int32 OnlyGood)
	{
		// step 3 round 2 (the newcomer's finding 3): another train: the quickest cure is a clone of a train that
		// runs (its orders come with it): its card's clone button glows, the train ringed until its card is open;
		// a clone standing in its depot then glows its start
		const wbg::TrainInfo* Run = nullptr;
		const wbg::TrainInfo* Idle = nullptr;
		for (const wbg::TrainInfo& I : Infos)
		{
			if (!I.has_engine) { continue; }
			const size_t No = C.orders(I.id).size();
			if (I.depot && I.stopped && No >= 2 && !Idle) { Idle = &I; }
			bool bGood = OnlyGood < 0;
			for (wbg::VehicleKind K : I.vehicles) { uint8 G = 0; int32 Cap = 0; bGood |= C.vehicle_carries_now(K, G, Cap) && int32(G) == OnlyGood; }
			if (!I.depot && !I.stopped && No >= 2 && !Run && bGood) { Run = &I; }
		}
		if (Idle)
		{
			Gd.Step = TEXT("start_train"); Gd.Train = Idle->id; Gd.Glow.Add(TEXT("depot_go")); Gd.Glow.Add(TEXT("train_go"));
			if (!(Game->Panel == EWbPanel::Train && Game->PanelId == Idle->id) && !(Game->Panel == EWbPanel::Depot && Game->PanelId == Idle->depot)) { Gd.Button = TEXT("trains"); DepotRing(); }
		}
		else if (Run)
		{
			Gd.Step = TEXT("second_train"); Gd.Train = Run->id; Gd.Glow.Add(TEXT("train_clone"));
			if (!(Game->Panel == EWbPanel::Train && Game->PanelId == Run->id))
			{
				Gd.Button = TEXT("trains");
				FVector Ep;
				if (Game->GetTrains() && Game->GetTrains()->EnginePos(Run->id, Ep))
				{
					const FVector M = Wb::ToMap(Ep);
					FWbGuideRing R; R.Kind = TEXT("train"); R.Picture = TEXT("veh_tank_engine"); R.Id = Run->id;
					R.Tiles = FIntRect(FMath::FloorToInt(M.X) - 1, FMath::FloorToInt(M.Y) - 1, FMath::FloorToInt(M.X) + 2, FMath::FloorToInt(M.Y) + 2);
					R.World = Ep; R.RadiusUU = 900.0f;
					Gd.Rings.Add(R);
				}
			}
		}
		else if (OnlyGood < 0) { Gd.Step = TEXT("second_train"); Gd.Button = OpenDepot; DepotRing(); }
	};

	auto BuyTile = [this](int32 G) -> FName
	{
		for (const FWbVehicleInfo& V : VehiclesV) { if (!V.bEngine && V.Good == G) { return FName(*FString::Printf(TEXT("buy_%d"), int32(V.Kind))); } }
		return NAME_None;
	};
	// a source of a good to serve, and a train for it: the two steps every raw good needs
	auto NeedGood = [&](int32 G, const TCHAR* ServeStep, const TCHAR* TrainStep) -> bool
	{
		bool bAnyServed = false;
		for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Source && !S.bDormant && S.bServed && S.Outputs.Num() && S.Outputs[0].Good == G) { bAnyServed = true; } }
		if (!bAnyServed)
		{
			const FWbSite* S = Nearest([G](const FWbSite& X) { return X.Kind == EWbSiteKind::Source && !X.bDormant && !X.bServed && X.Outputs.Num() && X.Outputs[0].Good == G; });
			if (!S) { return false; }
			Gd.Step = ServeStep; Gd.Button = TEXT("tool_station"); Ring(*S, TEXT("source"));
			return true;
		}
		if (!HasWagonFor(G)) { Gd.Step = TrainStep; Gd.Button = OpenDepot; Gd.Tile = BuyTile(G); DepotRing(); return true; }
		return false;
	};
	const int32 Coal = GoodIndex(TEXT("coal")), Ore = GoodIndex(TEXT("iron_ore")), People = GoodIndex(TEXT("passengers"));

	// 1. the first chain's own steps (FillPulse): a camp, the sawmill, its station, a depot, the first train
	const FString B = PulseV.ToString();
	bool bCampServed = false, bWorks = false, bWorksServed = false;
	int32 Engines = 0;
	for (const FWbSite& S : SitesV)
	{
		if (S.Kind == EWbSiteKind::Source && S.Source == 0) { bCampServed |= S.bServed; }
		if (S.Kind == EWbSiteKind::Works) { bWorks = true; bWorksServed |= S.bServed; }
	}
	for (const wbg::TrainInfo& I : Infos) { Engines += I.has_engine ? 1 : 0; }
	if (B == TEXT("research_open")) { Gd.Step = TEXT("choose_node"); Gd.Button = PulseV; }
	else if (!bCampServed) { Gd.Step = TEXT("serve_camp"); Gd.Button = TEXT("tool_station"); if (const FWbSite* S = Nearest([](const FWbSite& X) { return X.Kind == EWbSiteKind::Source && X.Source == 0 && !X.bServed; })) { Ring(*S, TEXT("source")); } }
	else if (!bWorks) { Gd.Step = TEXT("place_sawmill"); Gd.Button = TEXT("tool_works"); Gd.Tile = TEXT("works_kind_0"); }
	else if (!bWorksServed) { Gd.Step = TEXT("serve_works"); Gd.Button = TEXT("tool_station"); if (const FWbSite* S = Nearest([](const FWbSite& X) { return X.Kind == EWbSiteKind::Works && !X.bServed; })) { Ring(*S, TEXT("works")); } }
	else if (Ds.empty()) { Gd.Step = TEXT("build_depot"); Gd.Button = TEXT("tool_depot"); }
	else if (Engines == 0) { Gd.Step = TEXT("buy_train"); Gd.Button = OpenDepot; DepotRing(); }
	// 2. engines out of coal: coal first
	else if (CrawlingV.Num() > 0 && Coal >= 0 && NeedGood(Coal, TEXT("feed_engines"), TEXT("feed_engines"))) {}
	// 3. what the selected node's next deed needs: on an age map the core says it (wb::next_step: the nearest thing that
	// moves the first deed on, never a dead end)
	else if (bAgeRules && NodesV.IsValidIndex(SelectedV))
	{
		const wbg::NextStepInfo Ns = C.next_step(NodesV[SelectedV].CoreId);
		Gd.Deed = Ns.deed;
		if (NodesV[SelectedV].Deeds.IsValidIndex(Ns.deed) && NodesV[SelectedV].Deeds[Ns.deed].Good >= 0) { Gd.Good = NodesV[SelectedV].Deeds[Ns.deed].Picture; }
		auto SiteById = [this](uint32 Id) -> const FWbSite* { for (const FWbSite& S : SitesV) { if (S.Kind != EWbSiteKind::Station && S.Id == Id) { return &S; } } return nullptr; };
		const FWbSite* Sw = Ns.works ? SiteById(Ns.works) : nullptr;
		const FWbTown* T1 = Ns.town ? Town(Ns.town) : nullptr;
		const FWbTown* T2 = Ns.town2 ? Town(Ns.town2) : nullptr;
		// round 4 (the newcomer proof): one deed left and it wants trains: its cure (a clone of the running train, then
		// its Start) answers before the age's own lead (its case 3 glowed the depot button there)
		{
			int32 OpenN = 0;
			const FWbDeed* One = nullptr;
			for (const FWbDeed& Dd : NodesV[SelectedV].Deeds) { if (!Dd.bDone) { ++OpenN; One = &Dd; } }
			if (OpenN == 1 && One && (One->Kind == EWbDeedKind::TrainsRunning || One->Kind == EWbDeedKind::TrainsOwned)) { MoreTrains(-1); }
		}
		if (Gd.Step.IsNone()) switch (Ns.kind)
		{
		case 1:     // place a works
			for (const FWbWorksKind& K : WorksKindsV)
			{
				if (K.CoreKind != Ns.works_kind) { continue; }
				Gd.Step = K.Id == TEXT("ironworks") ? TEXT("place_ironworks") : K.Id == TEXT("brickworks") ? TEXT("place_brickworks") : K.Id == TEXT("steelworks") ? TEXT("place_steelworks") : TEXT("place_sawmill");
				Gd.Button = TEXT("tool_works"); Gd.Tile = FName(*FString::Printf(TEXT("works_kind_%d"), K.Index));
				if (K.Id == TEXT("steelworks"))
				{
					// step 3 (the plan, section 9): a ghost of the steelworks beside the far station of a coal line, else a
					// short line off from the ironworks' station
					uint32 Far = 0;
					for (const wbg::TrainInfo& I : Infos)
					{
						if (Far || !I.has_engine || Coal < 0) { continue; }
						bool bCoal = false;
						for (wbg::VehicleKind Vk : I.vehicles) { uint8 Cg = 0; int32 Cap = 0; bCoal |= C.vehicle_carries_now(Vk, Cg, Cap) && int32(Cg) == Coal; }
						if (!bCoal) { continue; }
						for (const wbg::Order& O : C.orders(I.id)) { const FWbSite* Ss = O.kind == wbg::OrderKind::Station ? Site(EWbSiteKind::Station, O.target) : nullptr; if (Ss && !Ss->GivesGoods.Contains(Coal)) { Far = O.target; break; } }
					}
					bool bGhost = Far && GhostWorks(K.Index, Far, FIntRect(), Gd);
					if (!bGhost)
					{
						const FWbSite* Iw = Nearest([](const FWbSite& X) { return X.Kind == EWbSiteKind::Works && X.KindId == TEXT("ironworks"); });
						const FWbSite* IwSt = Iw && Iw->Linked.Num() && SitesV.IsValidIndex(Iw->Linked[0]) ? &SitesV[Iw->Linked[0]] : nullptr;
						if (IwSt) { GhostWorks(K.Index, 0, IwSt->Tiles, Gd); } else if (Iw) { GhostWorks(K.Index, 0, Iw->Tiles, Gd); }
					}
				}
			}
			break;
		case 2:     // a station by a source nobody serves
			Gd.Step = !Sw || Sw->Source == 0 ? (bCampServed ? TEXT("second_camp") : TEXT("serve_camp")) : Sw->Source == 1 ? TEXT("serve_pit") : Sw->Source == 3 ? TEXT("serve_clay") : Sw->Source == 4 ? TEXT("serve_oil") /* step 4a */ : TEXT("serve_mine");
			Gd.Button = TEXT("tool_station");
			if (Sw) { Ring(*Sw, TEXT("source")); }
			// s3b-game-c1 (the blind tester: "Meer kampen, meer hout" lit only the Station button): the second line's two
			// ends pinned, the source and the works of the map its line goes to
			if (Ns.to_works) { if (const FWbSite* Tw = SiteById(Ns.to_works)) { Ring(*Tw, TEXT("works")); } }
			// step 4a : an oil well's pin stands on the station side the core guarantees (a
			// plain four-tile drag that builds as the land stands), facing the refinery its line goes to; that strip outlined
			if (Sw && Sw->Source == 4 && Gd.Rings.Num())
			{
				const FWbSite* Tw = Ns.to_works ? SiteById(Ns.to_works) : nullptr;
				const FIntPoint Tm = Tw ? FIntPoint((Tw->Tiles.Min.X + Tw->Tiles.Max.X) / 2, (Tw->Tiles.Min.Y + Tw->Tiles.Max.Y) / 2) : FIntPoint(0, 0);
				const wbg::Core::StationSideInfo Sd = C.station_side(Sw->Id, Tw != nullptr, Tm.X, Tm.Y);
				for (FWbGuideRing& R : Gd.Rings)
				{
					if (!Sd.ok || R.Id != Sw->Id) { continue; }
					R.Tiles = FIntRect(FMath::Min(Sd.ax, Sd.bx), FMath::Min(Sd.ay, Sd.by), FMath::Max(Sd.ax, Sd.bx) + 1, FMath::Max(Sd.ay, Sd.by) + 1);
					R.World = FWbAgeImpl::TileWorld(Game, (R.Tiles.Min.X + R.Tiles.Max.X) * 0.5, (R.Tiles.Min.Y + R.Tiles.Max.Y) * 0.5, 0.0);
					R.RadiusUU = float(Wb::TileUU * 2.5);
				}
			}
			break;
		case 3:     // a train with the right wagons for a source that has its station
			Gd.Step = !Sw || Sw->Source == 0 ? TEXT("second_train") : Sw->Source == 1 ? TEXT("coal_train") : Sw->Source == 3 ? TEXT("clay_train") : Sw->Source == 4 ? TEXT("oil_train") /* step 4a */ : TEXT("ore_train");
			Gd.Button = OpenDepot;
			if (Sw && Sw->Outputs.Num()) { Gd.Tile = BuyTile(Sw->Outputs[0].Good); }
			DepotRing();
			if (Sw) { Ring(*Sw, TEXT("source")); }
			break;
		case 4:     // a works short of a good: bring it (its source and train first, when there is none)
			if (Ns.good == GoodIndex(TEXT("iron")))
			{
				// step 3: iron rides on from an ironworks' station: a flat-wagon train from there (the core's tile is the
				// ironworks it rides from), then to the steelworks
				const FWbSite* Iw = nullptr;
				for (const FWbSite& X : SitesV) { if (X.Kind == EWbSiteKind::Works && X.KindId == TEXT("ironworks") && X.Tiles.Contains(FIntPoint(Ns.x, Ns.y))) { Iw = &X; } }
				if (!Iw) { Iw = Nearest([](const FWbSite& X) { return X.Kind == EWbSiteKind::Works && X.KindId == TEXT("ironworks"); }); }
				if (!HasWagonFor(Ns.good)) { Gd.Step = TEXT("iron_train"); Gd.Button = OpenDepot; Gd.Tile = BuyTile(Ns.good); DepotRing(); }
				else { Gd.Step = TEXT("feed_steelworks_iron"); if (Sw) { Ring(*Sw, TEXT("works")); } }
				if (Iw) { Ring(*Iw, TEXT("works")); }
			}
			else if (!NeedGood(Ns.good, Ns.good == Ore ? TEXT("serve_mine") : TEXT("serve_pit"), Ns.good == Ore ? TEXT("ore_train") : TEXT("coal_train")))
			{
				const bool bSteel = Sw && Sw->KindId == TEXT("steelworks");
				Gd.Step = Ns.good == Ore ? TEXT("feed_ironworks_ore") : bSteel ? TEXT("feed_steelworks_coal") : TEXT("feed_ironworks_coal");
				if (Sw) { Ring(*Sw, TEXT("works")); }
			}
			if (const FWbGood* Lg = Good(Ns.good)) { Gd.Good = Lg->Picture; }
			break;
		case 5:     // a station that serves a town (and track to the other)
			Gd.Step = T2 ? TEXT("link_towns") : TEXT("serve_town"); Gd.Button = TEXT("tool_station");
			if (T1) { TownRing(*T1); }
			if (T2) { TownRing(*T2); }
			break;
		case 6:     // a train with coaches between two towns
			Gd.Step = TEXT("passenger_train"); Gd.Button = OpenDepot; Gd.Tile = BuyTile(People); DepotRing();
			break;
		case 7:     // the town to grow: carry its people, bring what it wants
			Gd.Step = TEXT("grow_town");
			if (T1) { TownRing(*T1); }
			// step 3 (the plan, section 9): bricks are a town's best food: with no train carrying them yet, the depot's
			// covered van glows
			if (T1)
			{
				const int32 Br = GoodIndex(TEXT("bricks"));
				bool bWants = false;
				for (const FWbTownWant& Wt : T1->Wants) { bWants |= Wt.Good == Br && Wt.bOpen; }
				if (bWants && Br >= 0 && !HasWagonFor(Br)) { Gd.Step = TEXT("bricks_to_town"); Gd.Button = OpenDepot; Gd.Tile = BuyTile(Br); DepotRing(); Gd.Good = TEXT("good_bricks"); }
			}
			break;
		case 8: MoreTrains(-1); break;
		case 9: Gd.Step = TEXT("more_stations"); Gd.Button = TEXT("tool_station"); break;
		case 10:    // another node first
			Gd.Step = TEXT("choose_node"); Gd.Button = TEXT("research_open");
			for (const FWbNode& N : NodesV) { if (N.CoreId == Ns.other_node) { Gd.Node = N.Index; } }
			break;
		default: break;     // it counts up by itself while the trains run: nothing to point at
		}
	}
	else if (NodesV.IsValidIndex(SelectedV))
	{
		const FWbNode& N = NodesV[SelectedV];
		for (int32 I = 0; I < N.Deeds.Num() && Gd.Step.IsNone(); ++I)
		{
			const FWbDeed& D = N.Deeds[I];
			if (D.bDone) { continue; }
			Gd.Deed = I;
			if (D.Good >= 0) { Gd.Good = D.Picture; }
			switch (D.Kind)
			{
			case EWbDeedKind::TrainsRunning: case EWbDeedKind::TrainsOwned: MoreTrains(-1); break;     // step 3 round 2: the same cure as the age's step
			case EWbDeedKind::Stations: Gd.Step = TEXT("more_stations"); Gd.Button = TEXT("tool_station"); break;
			case EWbDeedKind::TownsLinked:
			{
				Gd.Step = TEXT("link_towns"); Gd.Button = TEXT("tool_track");
				TArray<const FWbTown*> By;
				for (const FWbTown& T : TownsV) { By.Add(&T); }
				By.Sort([&Focus](const FWbTown& A, const FWbTown& Bb) { return FVector::DistSquared2D(A.Anchor, Focus) < FVector::DistSquared2D(Bb.Anchor, Focus); });
				for (int32 K = 0; K < By.Num() && K < 2; ++K) { TownRing(*By[K]); }
				break;
			}
			case EWbDeedKind::SourcesServed:
			{
				// another source of that kind (a second camp)
				const int32 Src = D.Picture == TEXT("site_pit") ? 1 : D.Picture == TEXT("site_mine") ? 2 : 0;
				if (const FWbSite* S = Nearest([Src](const FWbSite& X) { return X.Kind == EWbSiteKind::Source && X.Source == Src && !X.bDormant && !X.bServed; }))
				{
					Gd.Step = Src == 0 ? TEXT("second_camp") : Src == 1 ? TEXT("serve_pit") : TEXT("serve_mine"); Gd.Button = TEXT("tool_station"); Ring(*S, TEXT("source"));
				}
				else { Gd.Step = Src == 0 ? TEXT("second_camp") : Src == 1 ? TEXT("coal_train") : TEXT("ore_train"); Gd.Button = OpenDepot; DepotRing(); }     // stations stand: a train must take the goods
				break;
			}
			case EWbDeedKind::Loaded:
				if (D.Good == Coal) { NeedGood(Coal, TEXT("serve_pit"), TEXT("coal_train")); }
				else if (D.Good == Ore) { NeedGood(Ore, TEXT("serve_mine"), TEXT("ore_train")); }
				break;
			case EWbDeedKind::Made:
			{
				// a made good: its works placed, served, and fed with every input
				int32 Kind = -1;
				for (const FWbWorksKind& K : WorksKindsV) { if (K.Makes.Contains(D.Good)) { Kind = K.Index; } }
				if (Kind < 0 || WorksKindsV[Kind].bLocked) { break; }
				const FWbSite* Works = Nearest([Kind](const FWbSite& X) { return X.Kind == EWbSiteKind::Works && X.WorksKind == Kind; });
				const bool bIron = WorksKindsV[Kind].Id == TEXT("ironworks");
				if (!Works) { Gd.Step = bIron ? TEXT("place_ironworks") : TEXT("place_sawmill"); Gd.Button = TEXT("tool_works"); Gd.Tile = FName(*FString::Printf(TEXT("works_kind_%d"), Kind)); }
				else if (!Works->bServed) { Gd.Step = TEXT("serve_works"); Gd.Button = TEXT("tool_station"); Ring(*Works, TEXT("works")); }
				else if (!bIron)
				{
					// round 3 (the brick proof went quiet while this deed filled): what speeds it, a second train of the
					// works' input (a clone of the one that runs: its orders come with it)
					for (int32 In : WorksKindsV[Kind].Takes) { if (Gd.Step.IsNone()) { MoreTrains(In); } }
				}
				else if (bIron && !Works->bWorking)
				{
					// which input it lacks: that good's source and train (ore first, as the works lists them)
					TArray<int32> Lacks = Works->Lacks;
					if (Lacks.Num() == 0) { for (const FWbGoodCount& X : Works->Inputs) { if (X.Count == 0) { Lacks.Add(X.Good); } } }
					for (int32 G : Lacks)
					{
						if (NeedGood(G, G == Ore ? TEXT("serve_mine") : TEXT("serve_pit"), G == Ore ? TEXT("ore_train") : TEXT("coal_train"))) { break; }
					}
					if (Gd.Step.IsNone() && Lacks.Num())
					{
						// trains exist: the works itself is where the goods must come (its station on a train's orders)
						Gd.Step = Lacks[0] == Ore ? TEXT("feed_ironworks_ore") : TEXT("feed_ironworks_coal"); Ring(*Works, TEXT("works"));
						if (const FWbGood* Lg = Good(Lacks[0])) { Gd.Good = Lg->Picture; }
					}
				}
				break;
			}
			case EWbDeedKind::PassengersCarried: case EWbDeedKind::TownsServed:
			{
				int32 Served = 0;
				for (const FWbTown& T : TownsV) { Served += T.bServed ? 1 : 0; }
				if (Served < 2)
				{
					// a station at a town (the nearest without one; with one served, the next one for the other end)
					if (const FWbTown* T = NearestTown([](const FWbTown& X) { return !X.bServed; })) { Gd.Step = TEXT("serve_town"); Gd.Button = TEXT("tool_station"); TownRing(*T); }
				}
				else if (People >= 0 && !HasWagonFor(People)) { Gd.Step = TEXT("passenger_train"); Gd.Button = OpenDepot; Gd.Tile = BuyTile(People); DepotRing(); }
				// step 3 round 2 (the newcomer's finding 3): more towns to serve than have a station: a ghost of a station by
				// the nearest town without one (it was a dead end: nothing pointed anywhere)
				else if (D.Kind == EWbDeedKind::TownsServed && Served < D.Need)
				{
					if (const FWbTown* T = NearestTown([](const FWbTown& X) { return !X.bServed; }))
					{
						Gd.Step = TEXT("serve_town"); Gd.Button = TEXT("tool_station"); TownRing(*T);
						StationGhostByTown(*T, Gd);
					}
				}
				break;
			}
			case EWbDeedKind::TownSize:
			{
				const FWbTown* Best = nullptr;
				for (const FWbTown& T : TownsV) { if (T.bServed && (!Best || T.Houses > Best->Houses)) { Best = &T; } }
				if (!Best)
				{
					if (const FWbTown* T = NearestTown([](const FWbTown& X) { return !X.bServed; })) { Gd.Step = TEXT("serve_town"); Gd.Button = TEXT("tool_station"); TownRing(*T); }
				}
				else if (People >= 0 && !HasWagonFor(People)) { Gd.Step = TEXT("passenger_train"); Gd.Button = OpenDepot; Gd.Tile = BuyTile(People); DepotRing(); }
				else if (Best->Pace == 0) { Gd.Step = TEXT("grow_town"); TownRing(*Best); }     // nobody travels: the town to carry people to and from
				break;
			}
			default: break;
			}
		}
	}
	else
	{
		bool bAny = false;
		for (const FWbNode& N : NodesV) { bAny |= N.State == EWbNodeState::Ready; }
		if (bAny) { Gd.Step = TEXT("choose_node"); Gd.Button = TEXT("research_open"); }
	}
	// 4. (playtest 2b findings 1 and 7) the selected node's deed only counts by itself: after a minute with nothing
	// built, ring what makes it go faster, one ring, gone at the next command; never again for a deed once a source was
	// added for it
	if (Gd.Step.IsNone() && AgeState.IsValid() && NodesV.IsValidIndex(SelectedV) && NodesV[SelectedV].State == EWbNodeState::Selected)
	{
		FWbAgeState& St = *AgeState;
		const FWbNode& N = NodesV[SelectedV];
		int32 Di = NodesV[SelectedV].Deeds.IsValidIndex(Gd.Deed) && !N.Deeds[Gd.Deed].bDone ? Gd.Deed : -1;
		for (int32 I = 0; I < N.Deeds.Num() && Di < 0; ++I) { if (!N.Deeds[I].bDone) { Di = I; } }
		const FWbDeed* D = N.Deeds.IsValidIndex(Di) ? &N.Deeds[Di] : nullptr;
		const int32 Key = N.Index * 16 + Di;
		if (D && D->bCounts && !St.WaitAnswered.Contains(Key))
		{
			// what feeds it now (the number that grows when he adds a source), and the thing to ring
			const FWbSite* Src = nullptr; const FWbTown* Tw = nullptr; int32 Fed = 0;
			const int32 Timber = GoodIndex(TEXT("timber")), Iron = GoodIndex(TEXT("iron")), Logs = GoodIndex(TEXT("logs"));
			auto SourceOf = [&](int32 Kind)     // 0 camp, 1 pit, 2 mine
			{
				for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Source && S.Source == Kind && S.bServed) { ++Fed; } }
				if (!Src) { Src = Nearest([Kind](const FWbSite& X) { return X.Kind == EWbSiteKind::Source && X.Source == Kind && !X.bDormant && !X.bServed; }); }
			};
			if (D->Kind == EWbDeedKind::PassengersCarried)
			{
				for (const FWbTown& T : TownsV) { Fed += T.bServed ? 1 : 0; }
				Tw = NearestTown([](const FWbTown& X) { return !X.bServed; });
			}
			else if (D->Kind == EWbDeedKind::TownSize)
			{
				// the town on the line that wants timber, once towns want it (Town supplies open)
				for (const FWbTown& T : TownsV)
				{
					for (const FWbTownWant& W : T.Wants) { if (W.Good == Timber && W.bOpen && W.Got > 0) { ++Fed; } }
				}
				const FWbTown* Best = nullptr;
				for (const FWbTown& T : TownsV)
				{
					if (!T.bServed) { continue; }
					for (const FWbTownWant& W : T.Wants) { if (W.Good == Timber && W.bOpen && W.Got == 0 && (!Best || T.Houses > Best->Houses)) { Best = &T; } }
				}
				Tw = Best;
			}
			else if (D->Good == Coal) { SourceOf(1); }
			else if (D->Good == Ore) { SourceOf(2); }
			else if (D->Good == Iron) { SourceOf(2); if (!Src) { SourceOf(1); } }
			else if (D->Good == Timber || D->Good == Logs) { SourceOf(0); }
			int32& Base = St.WaitBase.FindOrAdd(Key, -1);
			if (Base >= 0 && Fed > Base) { St.WaitAnswered.Add(Key); }     // he added one: done with this deed
			else if ((Src || Tw) && FPlatformTime::Seconds() - St.ActAt > FWbTune::Get().F(TEXT("guide.wait_after_s"), 60.0f))
			{
				if (Base < 0) { Base = Fed; }
				Gd.Step = TEXT("wait_faster"); Gd.bWait = true; Gd.Deed = Di;
				if (D->Good >= 0) { Gd.Good = D->Picture; }
				if (Src) { Ring(*Src, TEXT("source")); } else { TownRing(*Tw); }
			}
		}
	}
	if (Gd.Rings.Num() > 2) { Gd.Rings.SetNum(2); }
	PulseV = Gd.Button;
	GuideV = Gd;
}
