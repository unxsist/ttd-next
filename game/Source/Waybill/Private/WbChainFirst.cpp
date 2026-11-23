// n5-first (2026-11-23 evening): the first chain led by the hand, and trains that say when they cannot do their job.
//
// the player's first game of the age: two camp stations, a train of log wagons between them, no sawmill. The train loaded
// 80 logs and carried them for ever; nothing said why or what to do. Here:
//   - every train's trouble (FWbTrainTrouble): goods aboard (or that it loads) that no station on its orders takes,
//     nothing on its route its wagons carry, no route; a round icon in the tray while it lasts, its cure on a click
//     (docs/rules/21-trains-that-cannot-work.md);
//   - the first chain as links (camp, station, train, station, sawmill, timber) for the goal card, the present step
//     whatever order things were built in, a ghost of the sawmill where it fits; the step never goes quiet until the
//     first timber is in the stock.
// The interface draws it (Ui/WbFirst.cpp). Nothing here changes the game's state but through the player's own
// commands (a click on the ghost is the Works tool's click).
#include "WbChain.h"
#include "WbCamera.h"
#include "WbChainDraw.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTools.h"
#include "WbTrains.h"
#include "WbTune.h"

/** What the first chain's fill remembers between frames. */
struct FWbFirstState
{
	TMap<uint32, uint8> KindWas;            // train -> the trouble's kind last frame
	TMap<uint32, double> Since;             // train -> since when it holds
	TMap<uint32, uint32> NewsOf;            // train -> the news id told for it
	// the ghost's site, found again only when the map changed or what it is for changed
	uint64 GhostKey = ~0ull;
	uint64 GhostRev = ~0ull;
	double GhostAt = -1e9;
	bool bGhostOk = false;
	int32 Gx = 0, Gy = 0, Gt = 0;
	FIntRect GTiles;
	uint32 CuredTrain = 0;                  // the last train whose trouble was cured (a "start it" step follows)
};

class FWbFirstImpl
{
public:
	static FVector TileWorld(const UWbGame* G, double X, double Y)
	{
		const double Z = G->GetLand() ? G->GetLand()->SurfaceLevel(X, Y) : 0.0;
		return Wb::ToUE(X, Y, Z);
	}

	/** A station's platform tiles as a rectangle (Max exclusive). */
	static bool StationRect(const wbg::Core& C, uint32 Station, FIntRect& Out)
	{
		const wbg::StationView V = C.station_view(Station);
		if (!V.id || V.tiles.empty()) { return false; }
		FIntPoint Lo(INT32_MAX, INT32_MAX), Hi(INT32_MIN, INT32_MIN);
		for (const wbg::PlatformView& P : V.tiles) { Lo = FIntPoint(FMath::Min(Lo.X, P.x), FMath::Min(Lo.Y, P.y)); Hi = FIntPoint(FMath::Max(Hi.X, P.x), FMath::Max(Hi.Y, P.y)); }
		Out = FIntRect(Lo, Hi + FIntPoint(1, 1));
		return true;
	}

	/** The larger of the x and y gaps between two rectangles (0 when they touch or overlap). */
	static int32 Gap(const FIntRect& A, const FIntRect& B)
	{
		const int32 Dx = FMath::Max3(0, B.Min.X - (A.Max.X - 1), A.Min.X - (B.Max.X - 1));
		const int32 Dy = FMath::Max3(0, B.Min.Y - (A.Max.Y - 1), A.Min.Y - (B.Max.Y - 1));
		return FMath::Max(Dx, Dy);
	}

	/** A place for a works of a kind: beside Station (within its reach), or when Station is 0, some way off from Near
	 *  (where a line from a camp could run to it), never within a camp's or pit's reach of any station it would get.
	 *  Asked of the core (test), nearest first. */
	static bool FindWorksSite(UWbGame* G, const FWbChain& Ch, uint32 Station, const FIntRect& Near, const FWbWorksKind& K, int32& OutX, int32& OutY, int32& OutTurn, FIntRect& OutTiles)
	{
		const wbg::Core& C = G->Core();
		const int32 Reach = wbg::Core::reach();
		FIntRect Sr = Near;
		if (Station && !StationRect(C, Station, Sr)) { return false; }
		// sources on the map: a works within this many tiles of one would share its station with it (it loads there and
		// never unloads: rule 16, goods never go back where they came from)
		TArray<FIntRect> Sources;
		for (const FWbSite& S : Ch.Sites()) { if (S.Kind == EWbSiteKind::Source) { Sources.Add(S.Tiles); } }
		struct FCand { int32 X, Y, Turn, Score; };
		TArray<FCand> Cands;
		const FIntPoint Mid((Sr.Min.X + Sr.Max.X) / 2, (Sr.Min.Y + Sr.Max.Y) / 2);
		for (int32 Turn = 0; Turn < 2; ++Turn)
		{
			const FIntPoint Size = Turn ? FIntPoint(K.Size.Y, K.Size.X) : K.Size;
			const int32 Span = Station ? Reach + FMath::Max(Size.X, Size.Y) + 1 : 18;
			for (int32 Dy = -Span; Dy <= Span; ++Dy)
			{
				for (int32 Dx = -Span; Dx <= Span; ++Dx)
				{
					const FIntPoint Mn(Mid.X + Dx, Mid.Y + Dy);
					const FIntRect Fp(Mn, Mn + Size);
					const int32 Gp = Gap(Fp, Sr);
					int32 Score = 0;
					if (Station)
					{
						if (Gp > Reach || Gp < 2) { continue; }     // within reach, a tile clear of the platforms (and their track)
						Score = Gp * 10 + (Turn ? 1 : 0);
					}
					else
					{
						if (Gp < 9 || Gp > 16) { continue; }       // a short line off: room for its own station
						Score = FMath::Abs(Gp - 12) * 10 + (Turn ? 1 : 0);
					}
					// a new line's works: clear of every source, so its own station never loads goods there (beside a station
					// that stands, the station's reach is what it is already)
					bool bNearSource = false;
					if (!Station) { for (const FIntRect& Sc : Sources) { if (Gap(Fp, Sc) <= 2 * Reach + 2) { bNearSource = true; break; } } }
					if (bNearSource) { continue; }
					Cands.Add({ Mn.X, Mn.Y, Turn, Score });
				}
			}
		}
		Cands.Sort([](const FCand& A, const FCand& B) { return A.Score != B.Score ? A.Score < B.Score : A.Y != B.Y ? A.Y < B.Y : A.X < B.X; });
		const int32 MaxTests = FMath::Max(16, FMath::RoundToInt(FWbTune::Get().F(TEXT("first.ghost_tests"), 160.0f)));
		for (int32 i = 0; i < Cands.Num() && i < MaxTests; ++i)
		{
			wbg::Cmd Cm; Cm.kind = wbg::CmdKind::PlaceWorks; Cm.x = Cands[i].X; Cm.y = Cands[i].Y; Cm.dir = uint8(Cands[i].Turn); Cm.target = K.CoreKind;
			if (!C.test(Cm).ok) { continue; }
			const FIntPoint Size = Cands[i].Turn ? FIntPoint(K.Size.Y, K.Size.X) : K.Size;
			OutX = Cands[i].X; OutY = Cands[i].Y; OutTurn = Cands[i].Turn;
			OutTiles = FIntRect(FIntPoint(OutX, OutY), FIntPoint(OutX, OutY) + Size);
			return true;
		}
		return false;
	}

	/** The vehicle kind of the wagon that carries a good (open, in this age), 0xFF none. */
	static uint8 WagonFor(const FWbChain& Ch, int32 Good)
	{
		for (const FWbVehicleInfo& V : Ch.Vehicles()) { if (!V.bEngine && V.Good == Good && !V.bLocked && V.bInAge) { return V.Kind; } }
		return 0xFF;
	}

	/** The works kind (index) that takes a good and may be placed now, -1 none. */
	static int32 WorksTaking(const FWbChain& Ch, int32 Good)
	{
		for (const FWbWorksKind& K : Ch.WorksKinds()) { if (!K.bLocked && K.Takes.Contains(Good)) { return K.Index; } }
		return -1;
	}
};

// ------------------------------------------------------------------------------------------------ trains in trouble

void FWbChain::FillTroubles()
{
	if (!FirstState.IsValid()) { FirstState = MakeShared<FWbFirstState>(); }
	FWbFirstState& St = *FirstState;
	TMap<uint32, FWbTrainTrouble> Out;
	if (!Game || bSandbox || bStandIn) { TroublesV.Reset(); return; }
	const wbg::Core& C = Game->Core();
	const double Now = FPlatformTime::Seconds();
	const float After = FWbTune::Get().F(TEXT("first.trouble_after_s"), 4.0f);
	const int32 People = GoodIndex(TEXT("passengers"));
	for (const wbg::TrainInfo& I : C.train_infos())
	{
		if (!I.has_engine) { continue; }
		FWbTrainTrouble T;
		T.Train = I.id;
		// its stations, in order, once each
		TArray<uint32> Stations;
		for (const wbg::Order& O : C.orders(I.id)) { if (O.kind == wbg::OrderKind::Station && O.target) { Stations.AddUnique(O.target); } }
		// what its wagons carry
		TArray<int32> Carries;
		for (wbg::VehicleKind K : I.vehicles) { uint8 Gd = 0; int32 Cap = 0; if (wbg::Core::vehicle_carries(K, Gd, Cap) && Cap > 0) { Carries.AddUnique(int32(Gd)); } }
		auto StationSite = [this](uint32 Id) { return Site(EWbSiteKind::Station, Id); };
		// a station of its orders other than From takes Good (passengers: one in another town)
		auto Taker = [&](int32 Good, uint32 From) -> bool
		{
			const FWbSite* Fs = From ? StationSite(From) : nullptr;
			for (uint32 S : Stations)
			{
				if (S == From) { continue; }
				const FWbSite* Ss = StationSite(S);
				if (!Ss || !Ss->TakesGoods.Contains(Good)) { continue; }
				if (Good == People && Fs && Fs->Town && Fs->Town == Ss->Town) { continue; }
				return true;
			}
			return false;
		};
		if (Stations.Num() < 2)
		{
			T.Kind = EWbTrouble::NoRoute; T.Picture = TEXT("pic_station");
		}
		else
		{
			// 1. goods aboard that no other station of its orders takes (the player's: 80 logs between two camps)
			const wbg::TrainLoad L = C.train_cargo(I.id);
			int32 AboardAll = 0;
			for (const wbg::VehicleLoad& V : L.vehicles)
			{
				if (!V.carries || V.amount <= 0) { continue; }
				AboardAll += V.amount;
				if (T.Kind != EWbTrouble::None) { if (T.Good == int32(V.good)) { T.Aboard += V.amount; } continue; }
				if (Taker(int32(V.good), V.from)) { continue; }
				if (FWbFirstImpl::WorksTaking(*this, int32(V.good)) < 0) { continue; }    // no works could take it yet: nothing to cure
				T.Kind = EWbTrouble::StuckGoods; T.Good = int32(V.good); T.Aboard = V.amount;
			}
			// 2. goods it loads on its route that no station of its orders takes at all (it will carry them for ever). A
			// route that takes them somewhere is left alone until goods really are aboard with nowhere to go (1.): two
			// camps and a sawmill by one of them deliver first, and say the rest when it happens
			if (T.Kind == EWbTrouble::None)
			{
				for (uint32 S : Stations)
				{
					const FWbSite* Ss = StationSite(S);
					if (!Ss) { continue; }
					for (int32 Gd : Ss->GivesGoods)
					{
						if (T.Kind != EWbTrouble::None || !Carries.Contains(Gd) || Taker(Gd, S) || Taker(Gd, 0)) { continue; }
						if (FWbFirstImpl::WorksTaking(*this, Gd) < 0) { continue; }
						T.Kind = EWbTrouble::StuckGoods; T.Good = Gd;
					}
				}
			}
			// 3. nothing on its route that its wagons carry (wrong wagons, or none), and nothing aboard
			if (T.Kind == EWbTrouble::None && AboardAll == 0)
			{
				bool bFits = false;
				int32 Given = -1;
				for (uint32 S : Stations)
				{
					const FWbSite* Ss = StationSite(S);
					if (!Ss) { continue; }
					for (int32 Gd : Ss->GivesGoods)
					{
						bFits |= Carries.Contains(Gd);
						// the good to bring wagons for: a raw good first (logs), passengers last
						if (Given < 0 || (Given == People && Gd != People)) { if (FWbFirstImpl::WagonFor(*this, Gd) != 0xFF) { Given = Gd; } }
					}
				}
				if (!bFits && Given >= 0) { T.Kind = EWbTrouble::NothingToCarry; T.Good = Given; T.CureWagon = FWbFirstImpl::WagonFor(*this, Given); }
			}
			if (T.Kind == EWbTrouble::StuckGoods)
			{
				T.CureWorksKind = FWbFirstImpl::WorksTaking(*this, T.Good);
				// beside a station of its orders other than where the goods came from, one that does not give them itself
				// first (else what it loads there goes nowhere in turn), the nearest to the train
				uint32 From = 0;
				for (const wbg::VehicleLoad& V : L.vehicles) { if (V.carries && V.amount > 0 && int32(V.good) == T.Good) { From = V.from; } }
				if (!From)
				{
					// nothing aboard yet: it loads next where it heads now, so the works goes by another of its stations
					const std::vector<wbg::Order> Od = C.orders(I.id);
					if (Od.size() > 0)
					{
						const wbg::Order& Cur = Od[size_t(FMath::Clamp(I.current_order, 0, int32(Od.size()) - 1))];
						if (Cur.kind == wbg::OrderKind::Station) { From = Cur.target; }
					}
				}
				FVector Ep = FVector::ZeroVector;
				const bool bEp = Game->GetTrains() && Game->GetTrains()->EnginePos(I.id, Ep);
				double Best = 1e30;
				for (uint32 S : Stations)
				{
					const FWbSite* Ss = StationSite(S);
					if (!Ss || S == From) { continue; }
					double Score = (bEp ? FVector::Dist2D(Ss->Anchor, Ep) : 0.0) + (Ss->GivesGoods.Contains(T.Good) ? 1e7 : 0.0) + double(S);
					if (Score < Best) { Best = Score; T.CureStation = S; }
				}
			}
		}
		if (const FWbGood* Gg = Good(T.Good)) { if (T.Kind != EWbTrouble::NoRoute) { T.Picture = Gg->Picture; } }
		if (T.Kind == EWbTrouble::None) { St.KindWas.Remove(I.id); St.Since.Remove(I.id); continue; }
		// held a while before it is told: a train whose orders are being set up is not nagged at; a train still in its
		// depot is the guide's (it is not out yet)
		uint8& Was = St.KindWas.FindOrAdd(I.id, 0xFF);
		double& Since = St.Since.FindOrAdd(I.id, Now);
		if (Was != uint8(T.Kind)) { Was = uint8(T.Kind); Since = Now; }
		T.Since = Since;
		T.bShown = I.depot == 0 && Now - Since >= After;
		Out.Add(I.id, T);
	}
	// what was cured: a "start it" step follows for a train cured in its depot
	for (const TPair<uint32, FWbTrainTrouble>& Kv : TroublesV) { if (Kv.Value.bShown && !Out.Contains(Kv.Key)) { St.CuredTrain = Kv.Key; } }
	TroublesV = MoveTemp(Out);
	// the tray: one icon a train while its trouble lasts (FWbChain::Tick keeps it alive), a new one when it changes
	for (const TPair<uint32, FWbTrainTrouble>& Kv : TroublesV)
	{
		const FWbTrainTrouble& T = Kv.Value;
		if (!T.bShown || !bFilled) { continue; }
		const uint32* Told = St.NewsOf.Find(T.Train);
		bool bStill = false;
		if (Told) { for (const FWbNews& N : NewsV) { if (N.Id == *Told && N.Kind == EWbNewsKind::TrainStuck && N.Good == T.Good && N.Station == uint32(T.Kind)) { bStill = true; } } }
		if (bStill) { continue; }
		if (Told) { const uint32 Old = *Told; NewsV.RemoveAll([Old](const FWbNews& N) { return N.Id == Old; }); }
		const TCHAR* What = T.Kind == EWbTrouble::StuckGoods ? TEXT("nowhere to unload") : T.Kind == EWbTrouble::NothingToCarry ? TEXT("nothing to load") : TEXT("no route");
		FIntPoint Tile(-1, -1);
		FVector Ep;
		if (Game->GetTrains() && Game->GetTrains()->EnginePos(T.Train, Ep)) { const FVector M = Wb::ToMap(Ep); Tile = FIntPoint(FMath::FloorToInt(M.X), FMath::FloorToInt(M.Y)); }
		PostNews(EWbNewsKind::TrainStuck, T.Picture.IsNone() ? FName(TEXT("veh_tank_engine")) : T.Picture, FString::Printf(TEXT("Train %u: %s"), T.Train, What), Tile, T.Train, uint32(T.Kind));
		NewsV[0].Good = T.Good;
		St.NewsOf.Add(T.Train, NewsV[0].Id);
	}
	for (auto It = St.NewsOf.CreateIterator(); It; ++It) { const FWbTrainTrouble* T = TroublesV.Find(It.Key()); if (!T || !T->bShown) { It.RemoveCurrent(); } }
}

// ------------------------------------------------------------------------------------------------ the first chain

void FWbChain::FillFirst(FWbGuide& Gd)
{
	if (!FirstState.IsValid()) { FirstState = MakeShared<FWbFirstState>(); }
	FWbFirstState& St = *FirstState;
	if (!Game || bSandbox || bStandIn) { return; }
	const wbg::Core& C = Game->Core();
	const int32 Logs = GoodIndex(TEXT("logs")), Timber = GoodIndex(TEXT("timber"));
	if (Logs < 0 || Timber < 0) { return; }
	// done for good once timber has been made (a sawmill's count is kept in the save) or is in the stock
	if (!bFirstDone)
	{
		if (StockOf(Timber) > 0) { bFirstDone = true; }
		for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Works && S.Made > 0) { bFirstDone = true; } }
	}
	int32 SawKind = -1;
	for (const FWbWorksKind& K : WorksKindsV) { if (K.Makes.Contains(Timber)) { SawKind = K.Index; } }
	const FVector Focus = Game->GetRig() ? Game->GetRig()->Target().Focus : FVector::ZeroVector;
	auto SiteRing = [&](const FWbSite& S, const TCHAR* Kind)
	{
		FWbGuideRing R;
		R.Kind = Kind; R.Picture = S.Picture; R.Id = S.Id; R.Tiles = S.Tiles;
		if (R.Tiles.Width() <= 0 || R.Tiles.Height() <= 0 || R.Tiles.Width() > 5 || R.Tiles.Height() > 5)
		{
			const FIntPoint Mc = R.Tiles.Width() > 0 && R.Tiles.Height() > 0 ? FIntPoint((R.Tiles.Min.X + R.Tiles.Max.X) / 2, (R.Tiles.Min.Y + R.Tiles.Max.Y) / 2)
				: FIntPoint(FMath::FloorToInt(S.Anchor.X / Wb::TileUU), FMath::FloorToInt(-S.Anchor.Y / Wb::TileUU));
			R.Tiles = FIntRect(Mc.X - 2, Mc.Y - 2, Mc.X + 3, Mc.Y + 3);
		}
		R.World = S.Anchor; R.World.Z -= S.Kind == EWbSiteKind::Works ? 2000.0 : 900.0;
		R.RadiusUU = float(FMath::Max(S.Tiles.Width(), S.Tiles.Height()) * Wb::TileUU * 0.75);
		Gd.Rings.Add(R);
		if (!Gd.bGoTo) { Gd.GoTo = S.Anchor; Gd.bGoTo = true; }
	};
	auto TrainRing = [&](uint32 Train)
	{
		FVector Ep;
		if (!Game->GetTrains() || !Game->GetTrains()->EnginePos(Train, Ep)) { return; }
		const FVector M = Wb::ToMap(Ep);
		const FIntPoint Tl(FMath::FloorToInt(M.X), FMath::FloorToInt(M.Y));
		FWbGuideRing R;
		R.Kind = TEXT("train"); R.Picture = TEXT("veh_tank_engine"); R.Id = Train; R.Tiles = FIntRect(Tl.X - 1, Tl.Y - 1, Tl.X + 2, Tl.Y + 2);
		R.World = FWbFirstImpl::TileWorld(Game, Tl.X + 0.5, Tl.Y + 0.5); R.RadiusUU = 900.0f;
		Gd.Rings.Add(R);
		if (!Gd.bGoTo) { Gd.GoTo = Ep; Gd.bGoTo = true; }
	};
	auto DepotRing = [&](const wbg::DepotView& Dv)
	{
		FWbGuideRing R;
		R.Kind = TEXT("depot"); R.Picture = TEXT("depot"); R.Id = Dv.id; R.Tiles = FIntRect(Dv.x, Dv.y, Dv.x + 1, Dv.y + 1);
		R.World = FWbFirstImpl::TileWorld(Game, Dv.x + 0.5, Dv.y + 0.5); R.RadiusUU = 1100.0f;
		Gd.Rings.Add(R);
		if (!Gd.bGoTo) { Gd.GoTo = R.World; Gd.bGoTo = true; }
	};
	auto Nearest = [&](TFunctionRef<bool(const FWbSite&)> Want) -> const FWbSite*
	{
		const FWbSite* Best = nullptr; double Bd = 1e30;
		for (const FWbSite& S : SitesV) { if (Want(S)) { const double D = FVector::DistSquared2D(S.Anchor, Focus); if (D < Bd) { Bd = D; Best = &S; } } }
		return Best;
	};
	// a ghost of a works where it fits: beside Station, or (Station 0) a short line off from Near
	auto Ghost = [&](int32 KindIndex, uint32 Station, const FIntRect& Near)
	{
		if (!WorksKindsV.IsValidIndex(KindIndex)) { return; }
		const FWbWorksKind& K = WorksKindsV[KindIndex];
		const uint64 Key = (uint64(Station) << 32) ^ (uint64(uint32(KindIndex)) << 24) ^ uint64(uint32(Near.Min.X * 1024 + Near.Min.Y));
		const uint64 Rev = C.revision();
		const double Now = FPlatformTime::Seconds();
		if (Key != St.GhostKey || (Rev != St.GhostRev && Now - St.GhostAt > 0.5))
		{
			St.GhostKey = Key; St.GhostRev = Rev; St.GhostAt = Now;
			St.bGhostOk = FWbFirstImpl::FindWorksSite(Game, *this, Station, Near, K, St.Gx, St.Gy, St.Gt, St.GTiles);
		}
		if (!St.bGhostOk) { return; }
		Gd.bGhost = true; Gd.GhostKind = K.CoreKind; Gd.GhostX = St.Gx; Gd.GhostY = St.Gy; Gd.GhostTurn = St.Gt; Gd.GhostTiles = St.GTiles; Gd.GhostStation = Station;
		Gd.GoTo = FWbFirstImpl::TileWorld(Game, (St.GTiles.Min.X + St.GTiles.Max.X) * 0.5, (St.GTiles.Min.Y + St.GTiles.Max.Y) * 0.5); Gd.bGoTo = true;
	};

	// ---- what stands ----
	const std::vector<wbg::TrainInfo> Infos = C.train_infos();
	const std::vector<wbg::DepotView> Ds = C.depots();
	bool bCampServed = false, bSaw = false, bSawServed = false;
	for (const FWbSite& S : SitesV)
	{
		if (S.Kind == EWbSiteKind::Source && S.Source == 0) { bCampServed |= S.bServed; }
		if (S.Kind == EWbSiteKind::Works && S.WorksKind == SawKind) { bSaw = true; bSawServed |= S.bServed; }
	}
	// the log train: an engine with a log wagon (the one with the best route first)
	auto CarriesLogs = [&](const wbg::TrainInfo& I) { for (wbg::VehicleKind K : I.vehicles) { uint8 G = 0; int32 Cap = 0; if (wbg::Core::vehicle_carries(K, G, Cap) && int32(G) == Logs) { return true; } } return false; };
	const wbg::TrainInfo* LogTrain = nullptr;
	const wbg::TrainInfo* AnyEngine = nullptr;
	for (const wbg::TrainInfo& I : Infos)
	{
		if (!I.has_engine) { continue; }
		if (!AnyEngine) { AnyEngine = &I; }
		if (!CarriesLogs(I)) { continue; }
		if (!LogTrain || (TroublesV.Contains(LogTrain->id) && !TroublesV.Contains(I.id))) { LogTrain = &I; }
	}
	const FWbTrainTrouble* LogTrouble = LogTrain ? TroublesV.Find(LogTrain->id) : nullptr;
	const bool bLogLine = LogTrain && !LogTrouble && C.orders(LogTrain->id).size() >= 2;

	// ---- the links, for the goal card ----
	if (!bFirstDone)
	{
		auto Link = [&Gd](const TCHAR* Id, const TCHAR* Pic, bool bDone, bool bTrouble = false) { FWbChainLink L; L.Id = Id; L.Picture = Pic; L.bDone = bDone; L.bTrouble = bTrouble; Gd.Links.Add(L); };
		Link(TEXT("camp"), TEXT("site_camp"), true);
		Link(TEXT("camp_station"), TEXT("pic_station"), bCampServed);
		Link(TEXT("train"), TEXT("pic_veh_log_wagon_loaded"), bLogLine && !LogTrain->lost && LogTrain->status != wbg::TrainStatus::NoWay, LogTrain && (LogTrouble || LogTrain->lost || LogTrain->status == wbg::TrainStatus::NoWay));
		Link(TEXT("works_station"), TEXT("pic_station"), bSawServed);
		Link(TEXT("works"), TEXT("works_sawmill"), bSaw);
		Link(TEXT("timber"), TEXT("good_timber"), false);
		Gd.bFirst = true;
	}
	auto Present = [&Gd](const TCHAR* Id) { for (int32 i = 0; i < Gd.Links.Num(); ++i) { if (Gd.Links[i].Id == FName(Id)) { Gd.Present = i; } } };

	// ---- a train in trouble: its cure is the step (in the first chain and after it) ----
	const FWbTrainTrouble* Tr = nullptr;
	for (const TPair<uint32, FWbTrainTrouble>& Kv : TroublesV) { if (Kv.Value.bShown && (!Tr || Kv.Key < Tr->Train)) { Tr = &Kv.Value; } }
	if (!Tr && LogTrouble && !bFirstDone) { Tr = LogTrouble; }     // in the first chain, the log train's trouble at once (even in its depot)
	const bool bPanelOf = [&]() { return Tr && Game->Panel == EWbPanel::Train && Game->PanelId == Tr->Train; }();
	if (Tr)
	{
		const wbg::TrainInfo I = C.train(Tr->Train);
		Gd.Train = Tr->Train;
		switch (Tr->Kind)
		{
		case EWbTrouble::StuckGoods:
			Gd.Step = TEXT("cure_works"); Gd.Button = TEXT("tool_works");
			if (WorksKindsV.IsValidIndex(Tr->CureWorksKind)) { Gd.Tile = FName(*FString::Printf(TEXT("works_kind_%d"), Tr->CureWorksKind)); Ghost(Tr->CureWorksKind, Tr->CureStation, FIntRect()); }
			if (const FWbGood* Gg = Good(Tr->Good)) { Gd.Good = Gg->Picture; }
			Present(TEXT("works"));
			break;
		case EWbTrouble::NothingToCarry:
			if (I.depot)
			{
				// in its depot: the buy tray with the right wagon
				Gd.Step = TEXT("cure_wagons"); Gd.Button = NAME_None;
				Gd.Glow.Add(TEXT("depot_new"));
				if (Tr->CureWagon != 0xFF) { Gd.Glow.Add(FName(*FString::Printf(TEXT("buy_%d"), int32(Tr->CureWagon)))); }
				for (const wbg::DepotView& Dv : Ds) { if (Dv.id == I.depot) { DepotRing(Dv); } }
			}
			else { Gd.Step = TEXT("cure_to_depot"); Gd.Button = TEXT("trains"); Gd.Glow.Add(TEXT("train_depot")); TrainRing(Tr->Train); }
			if (const FWbGood* Gg = Good(Tr->Good)) { Gd.Good = Gg->Picture; }
			Present(TEXT("train"));
			break;
		default:
			Gd.Step = TEXT("cure_orders"); Gd.Button = bPanelOf || I.depot ? FName(NAME_None) : FName(TEXT("trains")); Gd.Glow.Add(TEXT("order_add")); Gd.Glow.Add(TEXT("depot_open"));
			if (I.depot) { for (const wbg::DepotView& Dv : Ds) { if (Dv.id == I.depot && Game->Panel != EWbPanel::Depot && !bPanelOf) { DepotRing(Dv); } } }
			else if (!bPanelOf) { TrainRing(Tr->Train); }
			Present(TEXT("train"));
			break;
		}
		return;
	}
	// a train cured in its depot, still standing there: start it
	if (St.CuredTrain)
	{
		const wbg::TrainInfo I = C.train(St.CuredTrain);
		if (I.id && I.has_engine && I.depot && I.stopped)
		{
			Gd.Step = TEXT("start_train"); Gd.Train = I.id; Gd.Glow.Add(TEXT("depot_go")); Gd.Glow.Add(TEXT("train_go"));
			for (const wbg::DepotView& Dv : Ds) { if (Dv.id == I.depot) { DepotRing(Dv); } }
			Present(TEXT("train"));
			return;
		}
		if (!I.id || !I.depot) { St.CuredTrain = 0; }
	}
	if (bFirstDone) { return; }

	// ---- the first chain, whatever was built first ----
	const FWbSite* Camp = Nearest([](const FWbSite& X) { return X.Kind == EWbSiteKind::Source && X.Source == 0 && !X.bDormant; });
	if (!bCampServed)
	{
		Gd.Step = TEXT("serve_camp"); Gd.Button = TEXT("tool_station");
		if (const FWbSite* S = Nearest([](const FWbSite& X) { return X.Kind == EWbSiteKind::Source && X.Source == 0 && !X.bServed && !X.bDormant; })) { SiteRing(*S, TEXT("source")); }
		Present(TEXT("camp_station"));
		return;
	}
	// the log train's route: a sawmill beside a station of it when it has one; else a short line off from the camp
	uint32 RouteStation = 0;
	if (LogTrain)
	{
		for (const wbg::Order& O : C.orders(LogTrain->id))
		{
			if (O.kind != wbg::OrderKind::Station) { continue; }
			const FWbSite* Ss = Site(EWbSiteKind::Station, O.target);
			if (Ss && !Ss->GivesGoods.Contains(Logs)) { RouteStation = O.target; break; }
		}
	}
	if (!RouteStation)
	{
		// no train yet: a station already built that reaches nothing (the line's far end) is where the sawmill belongs
		if (const FWbSite* S = Nearest([](const FWbSite& X) { return X.Kind == EWbSiteKind::Station && X.GivesGoods.Num() == 0 && X.TakesGoods.Num() == 0 && X.Town == 0; })) { RouteStation = S->Id; }
	}
	if (!bSaw)
	{
		Gd.Step = TEXT("place_sawmill"); Gd.Button = TEXT("tool_works");
		if (SawKind >= 0) { Gd.Tile = FName(*FString::Printf(TEXT("works_kind_%d"), SawKind)); }
		const FWbSite* Served = Nearest([](const FWbSite& X) { return X.Kind == EWbSiteKind::Source && X.Source == 0 && X.bServed; });
		FIntRect Near;
		if (Served && Served->Linked.Num() && SitesV.IsValidIndex(Served->Linked[0])) { Near = SitesV[Served->Linked[0]].Tiles; }
		else if (Served) { Near = Served->Tiles; }
		if (SawKind >= 0) { Ghost(SawKind, RouteStation, Near); }
		Present(TEXT("works"));
		return;
	}
	if (!bSawServed)
	{
		Gd.Step = TEXT("serve_works"); Gd.Button = TEXT("tool_station");
		if (const FWbSite* S = Nearest([SawKind](const FWbSite& X) { return X.Kind == EWbSiteKind::Works && X.WorksKind == SawKind && !X.bServed; })) { SiteRing(*S, TEXT("works")); }
		Present(TEXT("works_station"));
		return;
	}
	if (Ds.empty()) { Gd.Step = TEXT("build_depot"); Gd.Button = TEXT("tool_depot"); Present(TEXT("train")); return; }
	if (!AnyEngine)
	{
		Gd.Step = TEXT("buy_train"); Gd.Glow.Add(TEXT("depot_new")); Gd.Glow.Add(TEXT("buy_0"));
		const bool bDepotOpen = Game->Panel == EWbPanel::Depot;
		if (!bDepotOpen) { DepotRing(Ds[0]); }
		Present(TEXT("train"));
		return;
	}
	if (!LogTrain)
	{
		// an engine without log wagons: wagons from the depot (it must stand in one)
		const uint8 Wk = FWbFirstImpl::WagonFor(*this, Logs);
		const wbg::TrainInfo& E = *AnyEngine;
		Gd.Train = E.id;
		if (E.depot)
		{
			Gd.Step = TEXT("add_wagons"); Gd.Glow.Add(TEXT("depot_new"));
			if (Wk != 0xFF) { Gd.Glow.Add(FName(*FString::Printf(TEXT("buy_%d"), int32(Wk)))); }
			for (const wbg::DepotView& Dv : Ds) { if (Dv.id == E.depot && Game->Panel != EWbPanel::Depot) { DepotRing(Dv); } }
		}
		else { Gd.Step = TEXT("cure_to_depot"); Gd.Button = TEXT("trains"); Gd.Glow.Add(TEXT("train_depot")); TrainRing(E.id); }
		Present(TEXT("train"));
		return;
	}
	Gd.Train = LogTrain->id;
	if (C.orders(LogTrain->id).size() < 2)
	{
		Gd.Step = TEXT("set_orders"); Gd.Glow.Add(TEXT("order_add")); Gd.Glow.Add(TEXT("depot_open"));
		const bool bOpen = Game->Panel == EWbPanel::Train && Game->PanelId == LogTrain->id;
		if (!bOpen) { Gd.Button = TEXT("trains"); TrainRing(LogTrain->id); }
		// the two stations it should call at: the camp's and the sawmill's
		if (const FWbSite* S = Nearest([Logs](const FWbSite& X) { return X.Kind == EWbSiteKind::Station && X.GivesGoods.Contains(Logs); })) { SiteRing(*S, TEXT("station")); }
		if (const FWbSite* S = Nearest([Logs](const FWbSite& X) { return X.Kind == EWbSiteKind::Station && X.TakesGoods.Contains(Logs); })) { SiteRing(*S, TEXT("station")); }
		Present(TEXT("train"));
		return;
	}
	if (LogTrain->lost || LogTrain->status == wbg::TrainStatus::NoWay)
	{
		// no way between its stations: track
		Gd.Step = TEXT("lay_track"); Gd.Button = TEXT("tool_track");
		// still in its depot: the depot's doors are what the track must reach first (TTD: track to the depot by hand)
		if (LogTrain->depot) { for (const wbg::DepotView& Dv : Ds) { if (Dv.id == LogTrain->depot) { DepotRing(Dv); } } }
		for (const wbg::Order& O : C.orders(LogTrain->id)) { if (O.kind == wbg::OrderKind::Station) { if (const FWbSite* S = Site(EWbSiteKind::Station, O.target)) { if (Gd.Rings.Num() < 2) { SiteRing(*S, TEXT("station")); } } } }
		Present(TEXT("train"));
		return;
	}
	if (LogTrain->stopped)
	{
		Gd.Step = TEXT("start_train"); Gd.Glow.Add(TEXT("depot_go")); Gd.Glow.Add(TEXT("train_go"));
		if (LogTrain->depot) { for (const wbg::DepotView& Dv : Ds) { if (Dv.id == LogTrain->depot && Game->Panel != EWbPanel::Depot) { DepotRing(Dv); } } }
		else { TrainRing(LogTrain->id); }
		Present(TEXT("train"));
		return;
	}
	// all there: the logs are on their way; the timber link is the present one (no button: the train does it)
	Gd.Step = TEXT("first_wait"); Present(TEXT("timber"));
	FVector Ep;
	if (Game->GetTrains() && Game->GetTrains()->EnginePos(LogTrain->id, Ep)) { Gd.GoTo = Ep; Gd.bGoTo = true; }
	(void)Camp;
}

bool FWbChain::ActionFirst(const FString& Id)
{
	if (!Game) { return false; }
	if (Id == TEXT("guide_go"))
	{
		// "go there": the camera to the present step's place
		if (GuideV.bGoTo && Game->GetRig()) { Game->GetRig()->Target().Focus.X = GuideV.GoTo.X; Game->GetRig()->Target().Focus.Y = GuideV.GoTo.Y; }
		return true;
	}
	if (Id == TEXT("ghost_build"))
	{
		// one click on the ghost builds it: the Works tool's own command at the ghost's place
		if (!GuideV.bGhost) { return true; }
		wbg::Cmd Cm; Cm.kind = wbg::CmdKind::PlaceWorks; Cm.x = GuideV.GhostX; Cm.y = GuideV.GhostY; Cm.dir = uint8(GuideV.GhostTurn); Cm.target = uint32(GuideV.GhostKind);
		FWbTools& T = Game->Tools();
		T.LastExec = Game->Exec(Cm);
		T.bLastExecOk = T.LastExec.ok;
		++T.ExecCount;
		T.RefusedAt = T.LastExec.ok ? -1e9 : FPlatformTime::Seconds();
		if (T.LastExec.ok && T.GetTool() == EWbTool::Works) { T.QuietTile = T.HoverTile; T.QuietReach = 3; }
		if (T.LastExec.ok && FirstState.IsValid()) { FirstState->GhostKey = ~0ull; }
		Fill();
		return true;
	}
	if (Id.StartsWith(TEXT("cure_")))
	{
		// a train's trouble: to its cure (the camera, the tool or the panel that holds it)
		const uint32 Train = uint32(FCString::Atoi(*Id.RightChop(5)));
		const FWbTrainTrouble* T = TroublesV.Find(Train);
		const wbg::TrainInfo I = Game->Core().train(Train);
		if (!I.id) { return true; }
		auto Look = [this](const FVector& P) { if (Game->GetRig()) { Game->GetRig()->Target().Focus.X = P.X; Game->GetRig()->Target().Focus.Y = P.Y; } };
		for (FWbNews& N : NewsV) { if (N.Kind == EWbNewsKind::TrainStuck && N.Train == Train) { N.bNew = false; } }
		if (!T || T->Kind == EWbTrouble::NoRoute) { Game->OpenPanel(EWbPanel::Train, Train); FVector Ep; if (Game->GetTrains() && Game->GetTrains()->EnginePos(Train, Ep)) { Look(Ep); } return true; }
		if (T->Kind == EWbTrouble::StuckGoods)
		{
			// the Works tool with the works that takes the good, the camera on its ghost beside the train's station
			if (WorksKindsV.IsValidIndex(T->CureWorksKind))
			{
				Game->Action(FName(*FString::Printf(TEXT("works_kind_%d"), T->CureWorksKind)));
				if (Game->Tools().GetTool() != EWbTool::Works) { Game->Tools().SetTool(EWbTool::Works); }
			}
			FillGuide();
			if (GuideV.bGoTo) { Look(GuideV.GoTo); }
			return true;
		}
		// nothing to carry: the depot's buy tray with the right wagon, or the train's card with "to the depot"
		if (I.depot)
		{
			Game->OpenPanel(EWbPanel::Depot, I.depot);
			Game->DepotSel = Train; Game->bBuyList = true;
			const wbg::DepotView Dv = Game->Core().depot_view(I.depot);
			if (Dv.id) { Look(FWbFirstImpl::TileWorld(Game, Dv.x + 0.5, Dv.y + 0.5)); }
		}
		else { Game->OpenPanel(EWbPanel::Train, Train); FVector Ep; if (Game->GetTrains() && Game->GetTrains()->EnginePos(Train, Ep)) { Look(Ep); } }
		return true;
	}
	return false;
}
