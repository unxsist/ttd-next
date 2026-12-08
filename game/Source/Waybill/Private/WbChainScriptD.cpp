// Step 3d (the notes of step 3d-demand, docs/rules/28-demand.md): the scripts' words for demand.
//   expect asks_min N            at least N asks shown (served towns and the invitation)
//   expect asks_met N            at least N asks met since the game began
//   expect ask_invitation 1|0    an invitation is shown (or not)
//   expect ask_waits 1|0         a town waits at its room for its ask (or none does)
//   expect ask_come_min N        a served town's ask has at least N come
//   expect ask_trains_min N      a served town's ask has at least N trains that bring it
//   expect owed GOOD N           the stock owes at least N of the good (index or key); N 0: owes nothing
//   expect gift_left_min N       a town still has at least N gift houses to build
//   expect demand 1|0            the map is a demand map
//   expect area X0 Y0 X1 Y1      prints the tiles as text (a probe for scripts: . land, ~ water, h house, r road,
//                                # track, S station, D depot, W works, t trees); always ok
//   expect asks_dump             prints every shown ask (town, centre, good, amount, come, gift, states, stations,
//                                trains); always ok
//   until asksmet 0 N SEC        asks met reach N
//   until askcome 0 N SEC        a served town's ask has N come
//   until stalled 0 1 SEC        a town waits at its room
//   until asks 0 N SEC           N asks shown
//   until owed GOOD N SEC        the stock owes at least N of the good (GOOD the index)
//   until unowed GOOD 0 SEC      the stock owes nothing of the good
//   tokens: ask:N (the N-th served ask's town centre), askinv:0 (the invitation's), askst:N (the N-th served ask's
//   first station's middle)
#include "WbChain.h"
#include "WbGame.h"

bool FWbChain::ScriptExpectD(const TArray<FString>& A, bool& bOk, FString& Found) const
{
	const FString W = A.Num() > 1 ? A[1] : FString();
	auto S = [&](int32 k) { return A.Num() > k ? A[k] : FString(); };
	auto I = [&](int32 k) { return A.Num() > k ? FCString::Atoi(*A[k]) : 0; };
	if (!Game) { return false; }
	const wbg::Core& C = Game->Core();
	if (W == TEXT("demand")) { bOk = C.demand_map() == (I(2) != 0); Found = C.demand_map() ? TEXT("demand map") : TEXT("no demand"); return true; }
	if (W == TEXT("asks_min")) { bOk = AsksV.Num() >= I(2); Found = FString::Printf(TEXT("%d asks"), AsksV.Num()); return true; }
	if (W == TEXT("asks_met")) { const int64 N = C.asks_met(); bOk = N >= I(2); Found = FString::Printf(TEXT("%lld met"), (long long)N); return true; }
	if (W == TEXT("ask_invitation")) { bool b = false; for (const FWbAsk& X : AsksV) { b |= X.invitation; } bOk = b == (I(2) != 0); Found = b ? TEXT("an invitation") : TEXT("none"); return true; }
	if (W == TEXT("ask_waits")) { bool b = false; for (const FWbAsk& X : AsksV) { b |= X.waits; } bOk = b == (I(2) != 0); Found = b ? TEXT("a town waits") : TEXT("none waits"); return true; }
	if (W == TEXT("ask_come_min")) { int32 M = -1; for (const FWbAsk& X : AsksV) { if (!X.invitation) { M = FMath::Max(M, X.come); } } bOk = M >= I(2); Found = FString::Printf(TEXT("%d come"), M); return true; }
	if (W == TEXT("ask_trains_min")) { int32 M = 0; for (const FWbAsk& X : AsksV) { if (!X.invitation) { M = FMath::Max(M, int32(X.trains.Num())); } } bOk = M >= I(2); Found = FString::Printf(TEXT("%d trains"), M); return true; }
	if (W == TEXT("hemmed_min")) { int32 N = 0; for (const FWbTown& T : TownsV) { N += T.bHemmedIn ? 1 : 0; } bOk = N >= I(2); Found = FString::Printf(TEXT("%d hemmed in"), N); return true; }     // round two
	if (W == TEXT("gift_left_min")) { int32 M = 0; for (const FWbTown& T : TownsV) { M = FMath::Max(M, T.GiftLeft); } bOk = M >= I(2); Found = FString::Printf(TEXT("%d left"), M); return true; }
	if (W == TEXT("owed"))
	{
		const int32 G = FChar::IsDigit(S(2).Len() ? S(2)[0] : TCHAR('x')) ? I(2) : GoodIndex(FName(*S(2)));
		int64 Owed = 0;
		for (const FWbStockChip& Sc : StockV) { if (Sc.Good == G) { Owed = Sc.Owed; } }
		bOk = I(3) == 0 ? Owed == 0 : Owed >= I(3);
		Found = FString::Printf(TEXT("owes %lld"), (long long)Owed);
		return true;
	}
	if (W == TEXT("asks_dump"))
	{
		bOk = true;
		for (const FWbAsk& X : AsksV)
		{
			const FWbTown* T = Town(X.town);
			FString Sts, Trs;
			for (uint32 Sx : X.stations) { Sts += FString::Printf(TEXT("%u,"), Sx); }
			for (uint32 Tx : X.trains) { Trs += FString::Printf(TEXT("%u,"), Tx); }
			Found += FString::Printf(TEXT("[town %u %s at %d,%d tiles %d,%d-%d,%d: good %d %d/%d gift %d inv %d waits %d st %s tr %s] "), X.town, T ? *T->Name : TEXT("?"), X.cx, X.cy,
				T ? T->Tiles.Min.X : 0, T ? T->Tiles.Min.Y : 0, T ? T->Tiles.Max.X : 0, T ? T->Tiles.Max.Y : 0, int32(X.good), X.come, X.amount, X.gift, X.invitation ? 1 : 0, X.waits ? 1 : 0, *Sts, *Trs);
		}
		for (const FWbSite& Sx : SitesV) { if (Sx.Kind == EWbSiteKind::Station) { Found += FString::Printf(TEXT("{station %u %d,%d-%d,%d} "), Sx.Id, Sx.Tiles.Min.X, Sx.Tiles.Min.Y, Sx.Tiles.Max.X, Sx.Tiles.Max.Y); } }
		for (const wbg::DepotView& Dv : C.depots()) { Found += FString::Printf(TEXT("{depot %u %d,%d exit %d} "), Dv.id, Dv.x, Dv.y, int32(Dv.exit)); }
		return true;
	}
	if (W == TEXT("trains_dump"))     // expect trains_dump: every train (status, wait, its order now, its orders) and the core's hints
	{
		bOk = true;
		for (const wbg::TrainInfo& Ti : C.train_infos())
		{
			FString Od;
			for (const wbg::Order& O : C.orders(Ti.id)) { Od += FString::Printf(TEXT("%s%u,"), O.kind == wbg::OrderKind::Depot ? TEXT("d") : TEXT("s"), O.target); }
			Found += FString::Printf(TEXT("[train %u status %d stopped %d depot %u order %d/%d (%s) wait '%s' lost %d] "), Ti.id, int32(Ti.status), Ti.stopped ? 1 : 0, Ti.depot, Ti.current_order, Ti.order_count, *Od, UTF8_TO_TCHAR(C.wait_text(Ti.id).c_str()), Ti.lost ? 1 : 0);
		}
		for (const wbg::Hint& H : C.hints())
		{
			FString Tr; for (uint32 X : H.trains) { Tr += FString::Printf(TEXT("%u,"), X); }
			Found += FString::Printf(TEXT("{hint %d trains %s at %d,%d fix %d %d,%d: %s} "), int32(H.kind), *Tr, H.x, H.y, H.has_fix ? 1 : 0, H.fix_x, H.fix_y, UTF8_TO_TCHAR(H.text.c_str()));
		}
		return true;
	}
	if (W == TEXT("towns_dump"))     // expect towns_dump: every town (id, name, centre, bounds, houses, room, waits, gift left)
	{
		bOk = true;
		for (const FWbTown& T : TownsV) { Found += FString::Printf(TEXT("[%u %s c %d,%d tiles %d,%d-%d,%d h %d room %d waits %d gift %d] "), T.Id, *T.Name, T.Centre.X, T.Centre.Y, T.Tiles.Min.X, T.Tiles.Min.Y, T.Tiles.Max.X, T.Tiles.Max.Y, T.Houses, T.Room, T.bWaits ? 1 : 0, T.GiftLeft); }
		Found += FString::Printf(TEXT("map %d x %d"), C.width(), C.height());
		return true;
	}
	if (W == TEXT("area"))
	{
		bOk = true;
		const int32 X0 = FMath::Max(0, I(2)), Y0 = FMath::Max(0, I(3)), X1 = FMath::Min(C.width() - 1, I(4)), Y1 = FMath::Min(C.height() - 1, I(5));
		Found = FString::Printf(TEXT("area %d,%d-%d,%d (rows from y %d up; columns from x %d):\n"), X0, Y0, X1, Y1, Y1, X0);
		for (int32 Y = Y1; Y >= Y0 && Y1 - Y0 < 80; --Y)
		{
			FString Row = FString::Printf(TEXT("%3d "), Y);
			for (int32 X = X0; X <= X1 && X1 - X0 < 120; ++X)
			{
				const wbg::Tile T = C.tile(X, Y);
				TCHAR Ch = TEXT('.');
				if (T.water || T.river) { Ch = TEXT('~'); }
				else if (T.station) { Ch = TEXT('S'); }
				else if (T.depot) { Ch = TEXT('D'); }
				else if (T.works) { Ch = TEXT('W'); }
				else if (T.pieces & 0x3F) { Ch = TEXT('#'); }
				else if (T.house) { Ch = TEXT('h'); }
				else if (T.road) { Ch = TEXT('r'); }
				else if (T.trees >= 2) { Ch = TEXT('t'); }
				Row.AppendChar(Ch);
			}
			Found += Row + TEXT("\n");
		}
		return true;
	}
	return false;
}

bool FWbChain::ScriptUntilD(const FString& What, uint32 A, int32 N, bool& bMet) const
{
	if (!Game) { return false; }
	if (What == TEXT("asksmet")) { bMet = Game->Core().asks_met() >= N; return true; }
	if (What == TEXT("askcome")) { bMet = false; for (const FWbAsk& X : AsksV) { bMet |= !X.invitation && X.come >= N; } return true; }
	if (What == TEXT("stalled")) { bMet = false; for (const FWbAsk& X : AsksV) { bMet |= X.waits; } return true; }
	if (What == TEXT("asks")) { bMet = AsksV.Num() >= N; return true; }
	if (What == TEXT("giftleft")) { int32 M = 0; for (const FWbTown& T : TownsV) { M = FMath::Max(M, T.GiftLeft); } bMet = M <= N; return true; }     // until giftleft 0 N SEC: every town has at most N gift houses still to build
	if (What == TEXT("owed") || What == TEXT("unowed"))
	{
		int64 Owed = 0;
		for (const FWbStockChip& Sc : StockV) { if (Sc.Good == int32(A)) { Owed = Sc.Owed; } }
		bMet = What == TEXT("owed") ? Owed >= N : Owed == 0;
		return true;
	}
	return false;
}

bool FWbChain::ScriptTileD(const FString& Tok, FVector2D& Out) const
{
	auto Nth = [this](int32 N) -> const FWbAsk* { int32 K = 0; for (const FWbAsk& X : AsksV) { if (!X.invitation) { if (K++ == N) { return &X; } } } return nullptr; };
	if (Tok.StartsWith(TEXT("askinv:")))
	{
		for (const FWbAsk& X : AsksV) { if (X.invitation) { Out = FVector2D(X.cx + 0.5, X.cy + 0.5); return true; } }
		return false;
	}
	if (Tok.StartsWith(TEXT("askst:")))
	{
		const FWbAsk* X = Nth(FCString::Atoi(*Tok.Mid(6)));
		if (!X || X->stations.Num() == 0) { return false; }
		const FWbSite* S = Site(EWbSiteKind::Station, X->stations[0]);
		if (!S) { return false; }
		Out = FVector2D((S->Tiles.Min.X + S->Tiles.Max.X) * 0.5, (S->Tiles.Min.Y + S->Tiles.Max.Y) * 0.5);
		return true;
	}
	if (Tok.StartsWith(TEXT("ask:")))
	{
		const FWbAsk* X = Nth(FCString::Atoi(*Tok.Mid(4)));
		if (!X) { return false; }
		Out = FVector2D(X->cx + 0.5, X->cy + 0.5);
		return true;
	}
	return false;
}
