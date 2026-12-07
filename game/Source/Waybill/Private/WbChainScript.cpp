// Step 2a: the scripted player's commands and checks for the chain (WbChain.h, WbScript.h).
#include "WbChain.h"
#include "WbAudio.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "WbWorld.h"
#include "WbCamera.h"
#include "WbChainDraw.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbTools.h"
#include "WbTune.h"
#include "WbTrains.h"
#include "WbWarmup.h"

#include "Components/PrimitiveComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "ProceduralMeshComponent.h"

namespace
{
	/** A good in a script line: its id (logs, timber, coal, iron_ore, iron, passengers) or its index. */
	int32 ScriptGood(const FWbChain& Ch, const FString& S)
	{
		const int32 I = Ch.GoodIndex(FName(*S));
		return I >= 0 ? I : FCString::Atoi(*S);
	}
	bool Compare(int64 Have, const FString& Op, int64 Want)
	{
		if (Op == TEXT(">=")) { return Have >= Want; }
		if (Op == TEXT("<=")) { return Have <= Want; }
		if (Op == TEXT(">")) { return Have > Want; }
		if (Op == TEXT("<")) { return Have < Want; }
		return Have == Want;
	}
	const TCHAR* StateName(EWbNodeState S)
	{
		switch (S)
		{
		case EWbNodeState::Ready: return TEXT("ready");
		case EWbNodeState::Selected: return TEXT("selected");
		case EWbNodeState::Open: return TEXT("open");
		default: return TEXT("later");
		}
	}
}

bool FWbChain::ScriptTile(const FString& Tok, FVector2D& Out) const
{
	if (ScriptTileD(Tok, Out)) { return true; }     // 3d: ask:N, askinv:0, askst:N
	if (ScriptTile3(Tok, Out)) { return true; }     // step 4a: focus:<...> (WbChainScript3.cpp)
	if (Tok.StartsWith(TEXT("tile:")))     // 3b: tile:X,Y, a map point (for chain cam over a planned run)
	{
		TArray<FString> P; Tok.Mid(5).ParseIntoArray(P, TEXT(","));
		if (P.Num() < 2) { return false; }
		Out = FVector2D(FCString::Atod(*P[0]), FCString::Atod(*P[1]));
		return true;
	}
	// 2b: a camp is the woodcutters' (Source 0); pit:<n> and mine:<n> the other sources; town:<n> a town's centre;
	// site:<id> a source or works by the core's id
	auto Nth = [this](EWbSiteKind K, int32 N, FVector2D& O, int32 Source = 0)
	{
		int32 I = 0;
		for (const FWbSite& S : SitesV)
		{
			if (S.Kind != K || (K == EWbSiteKind::Source && S.Source != Source)) { continue; }
			if (I++ == N) { O = FVector2D((S.Tiles.Min.X + S.Tiles.Max.X) * 0.5, (S.Tiles.Min.Y + S.Tiles.Max.Y) * 0.5); return true; }
		}
		return false;
	};
	if (Tok.StartsWith(TEXT("camp:"))) { return Nth(EWbSiteKind::Camp, FCString::Atoi(*Tok.Mid(5)), Out); }
	if (Tok.StartsWith(TEXT("works:")) && !Tok.Mid(6).IsNumeric())     // step 3: works:steelworks, a works by its kind
	{
		for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Works && S.KindId == FName(*Tok.Mid(6))) { Out = FVector2D((S.Tiles.Min.X + S.Tiles.Max.X) * 0.5, (S.Tiles.Min.Y + S.Tiles.Max.Y) * 0.5); return true; } }
		return false;
	}
	if (Tok.StartsWith(TEXT("works:"))) { return Nth(EWbSiteKind::Works, FCString::Atoi(*Tok.Mid(6)), Out); }
	if (Tok.StartsWith(TEXT("pit:"))) { return Nth(EWbSiteKind::Source, FCString::Atoi(*Tok.Mid(4)), Out, 1); }
	if (Tok.StartsWith(TEXT("mine:"))) { return Nth(EWbSiteKind::Source, FCString::Atoi(*Tok.Mid(5)), Out, 2); }
	if (Tok.StartsWith(TEXT("givesst:")) || Tok.StartsWith(TEXT("takesst:")))     // step 3: the station that gives (or takes) a good: givesst:clay
	{
		const bool bGives = Tok.StartsWith(TEXT("givesst:"));
		const int32 G = GoodIndex(FName(*Tok.Mid(8)));
		for (const FWbSite& S : SitesV)
		{
			if (S.Kind != EWbSiteKind::Station || !(bGives ? S.GivesGoods : S.TakesGoods).Contains(G)) { continue; }
			Out = FVector2D((S.Tiles.Min.X + S.Tiles.Max.X) * 0.5, (S.Tiles.Min.Y + S.Tiles.Max.Y) * 0.5);
			return true;
		}
		return false;
	}
	if (Tok.StartsWith(TEXT("hidden:")))     // 3b: hidden:E, the guide's kept (not shown) command's start (0) or end (1) tile
	{
		if (GuideFullV.HidKind == 0) { return false; }
		Out = Tok.Mid(7) == TEXT("1") ? FVector2D(GuideFullV.HidX1 + 0.5, GuideFullV.HidY1 + 0.5) : FVector2D(GuideFullV.HidX + 0.5, GuideFullV.HidY + 0.5);
		return true;
	}
	if (Tok.StartsWith(TEXT("hidhintend:")) || Tok.StartsWith(TEXT("hidcurve:")))     // 3b: as hintend:/hintcurve: on the kept way
	{
		const bool bEnd = Tok.StartsWith(TEXT("hidhintend:"));
		TArray<FString> P; Tok.Mid(bEnd ? 11 : 9).ParseIntoArray(P, TEXT(":"));
		const int32 N = P.Num() > 0 ? FCString::Atoi(*P[0]) : 0, E = P.Num() > 1 ? FCString::Atoi(*P[1]) : 0;
		if (!GuideFullV.HidHint.IsValidIndex(N)) { return false; }
		const FWbGuideCmd& G = GuideFullV.HidHint[N];
		if (bEnd) { Out = E == 0 ? FVector2D(G.X + 0.5, G.Y + 0.5) : FVector2D(G.X1 + 0.5, G.Y1 + 0.5); return true; }
		const bool bE = G.Piece == wbg::PieceSE || G.Piece == wbg::PieceNE, bN = G.Piece == wbg::PieceNW || G.Piece == wbg::PieceNE;
		Out = FVector2D(G.X + (bE ? 0.75 : 0.25), G.Y + (bN ? 0.75 : 0.25));
		return true;
	}
	if (Tok.StartsWith(TEXT("ghostend:")))     // 3b: ghostend:E, the guide's command ghost's start (0) or end (1) tile
	{
		if (GuideFullV.CmdKind == 0) { return false; }
		Out = Tok.Mid(9) == TEXT("1") ? FVector2D(GuideFullV.CmdX1 + 0.5, GuideFullV.CmdY1 + 0.5) : FVector2D(GuideFullV.CmdX + 0.5, GuideFullV.CmdY + 0.5);
		return true;
	}
	if (Tok.StartsWith(TEXT("hintend:")))     // 3b: hintend:N:E, the tile at end E (0, 1) of the N-th run of the dotted way
	{
		TArray<FString> P; Tok.Mid(8).ParseIntoArray(P, TEXT(":"));
		const int32 N = P.Num() > 0 ? FCString::Atoi(*P[0]) : 0, E = P.Num() > 1 ? FCString::Atoi(*P[1]) : 0;
		if (!GuideFullV.HintCmds.IsValidIndex(N)) { return false; }
		const FWbGuideCmd& G = GuideFullV.HintCmds[N];
		Out = E == 0 ? FVector2D(G.X + 0.5, G.Y + 0.5) : FVector2D(G.X1 + 0.5, G.Y1 + 0.5);
		return true;
	}
	if (Tok.StartsWith(TEXT("hintcurve:")))     // 3b: hintcurve:N, inside the N-th piece's tile, near the corner its curve turns round
	{
		const int32 N = FCString::Atoi(*Tok.Mid(10));
		if (!GuideFullV.HintCmds.IsValidIndex(N)) { return false; }
		const FWbGuideCmd& G = GuideFullV.HintCmds[N];
		const bool bE = G.Piece == wbg::PieceSE || G.Piece == wbg::PieceNE, bN = G.Piece == wbg::PieceNW || G.Piece == wbg::PieceNE;
		Out = FVector2D(G.X + (bE ? 0.75 : 0.25), G.Y + (bN ? 0.75 : 0.25));
		return true;
	}
	if (Tok.StartsWith(TEXT("hint:")))     // step 3 round 2: hint:N, the middle of the N-th run of the guide's dotted way
	{
		const int32 N = FCString::Atoi(*Tok.Mid(5));
		if (!GuideFullV.HintCmds.IsValidIndex(N)) { return false; }
		const FWbGuideCmd& G = GuideFullV.HintCmds[N];
		Out = FVector2D((G.X + G.X1) * 0.5 + 0.5, (G.Y + G.Y1) * 0.5 + 0.5);
		return true;
	}
	if (Tok == TEXT("depot:last"))     // step 3: the newest depot
	{
		uint32 Best = 0;
		for (const wbg::DepotView& Dv : Game->Core().depots()) { if (Dv.id > Best) { Best = Dv.id; Out = FVector2D(Dv.x + 0.5, Dv.y + 0.5); } }
		return Best != 0;
	}
	if (Tok == TEXT("town:big"))     // step 3: the largest town (its centre)
	{
		const FWbTown* Big = nullptr;
		for (const FWbTown& T : TownsV) { if (!Big || T.Houses > Big->Houses) { Big = &T; } }
		if (!Big) { return false; }
		Out = FVector2D(Big->Centre.X + 0.5, Big->Centre.Y + 0.5);
		return true;
	}
	if (Tok.StartsWith(TEXT("claypit:")))     // step 3: the n-th clay pit
	{
		int32 K = FCString::Atoi(*Tok.Mid(8));
		for (const FWbSite& S : SitesV) { if (S.KindId == TEXT("clay_pit") && K-- == 0) { Out = FVector2D((S.Tiles.Min.X + S.Tiles.Max.X) * 0.5, (S.Tiles.Min.Y + S.Tiles.Max.Y) * 0.5); return true; } }
		return false;
	}
	if (Tok.StartsWith(TEXT("town:")))
	{
		const int32 N = FCString::Atoi(*Tok.Mid(5));
		if (!TownsV.IsValidIndex(N)) { return false; }
		Out = FVector2D(TownsV[N].Centre.X + 0.5, TownsV[N].Centre.Y + 0.5);
		return true;
	}
	if (Tok.StartsWith(TEXT("ghost:")))     // n5-first: the middle of the guide's ghost (ghost:0)
	{
		if (!GuideFullV.bGhost && GuideFullV.CmdKind == 0) { return false; }
		const FIntRect& R = GuideFullV.bGhost ? GuideFullV.GhostTiles : GuideFullV.CmdTiles;     // round 2: or the station, line or depot
		Out = FVector2D((R.Min.X + R.Max.X) * 0.5, (R.Min.Y + R.Max.Y) * 0.5);
		// s3c-track-d: a works' ghost: the middle of the tile the Works tool must hover to place exactly that footprint
		// (FWbTools::WorksTiles centres it on the hovered tile); the footprint's own middle lies on a tile edge for an even
		// side, and a pixel's change of the camera put the works a tile off (smoke_first's second sawmill, 62,88 for 63,88)
		if (GuideFullV.bGhost && R.Width() > 0 && R.Height() > 0) { Out = FVector2D(R.Min.X + (R.Width() - 1) / 2 + 0.5, R.Min.Y + (R.Height() - 1) / 2 + 0.5); }
		return true;
	}
	if (Tok.StartsWith(TEXT("log:")))     // s3c-c: the place a log line names (log:<key>), where its click flies
	{
		for (const FWbLogLine& L : LogV) { if (L.Key == Tok.Mid(4) && L.bPlace) { const FVector M = Wb::ToMap(L.Place); Out = FVector2D(M.X, M.Y); return true; } }
		return false;
	}
	if (Tok.StartsWith(TEXT("station:")))     // n5-first: a station's platforms, their middle (station:<id>)
	{
		const wbg::StationView V = Game ? Game->Core().station_view(uint32(FCString::Atoi(*Tok.Mid(8)))) : wbg::StationView();
		if (!V.id || V.tiles.empty()) { return false; }
		double Sx = 0, Sy = 0;
		for (const wbg::PlatformView& P : V.tiles) { Sx += P.x + 0.5; Sy += P.y + 0.5; }
		Out = FVector2D(Sx / V.tiles.size(), Sy / V.tiles.size());
		return true;
	}
	if (Tok.StartsWith(TEXT("ring:")))     // the guide's n-th ring (the middle of what it rings)
	{
		const int32 N = FCString::Atoi(*Tok.Mid(5));
		if (!GuideFullV.Rings.IsValidIndex(N)) { return false; }
		const FIntRect& R = GuideFullV.Rings[N].Tiles;
		Out = FVector2D((R.Min.X + R.Max.X) * 0.5, (R.Min.Y + R.Max.Y) * 0.5);
		return true;
	}
	if (Tok.StartsWith(TEXT("townof:")))     // the town a station serves
	{
		const FWbSite* St = Site(EWbSiteKind::Station, uint32(FCString::Atoi(*Tok.Mid(7))));
		const FWbTown* T = St ? Town(St->Town) : nullptr;
		if (!T) { return false; }
		Out = FVector2D(T->Centre.X + 0.5, T->Centre.Y + 0.5);
		return true;
	}
	if (Tok.StartsWith(TEXT("bsite:")))     // the n-th building site standing now
	{
		const int32 N = FCString::Atoi(*Tok.Mid(6));
		if (!BuildSitesV.IsValidIndex(N)) { return false; }
		Out = FVector2D(BuildSitesV[N].Tile.X + 0.5, BuildSitesV[N].Tile.Y + 0.5);
		return true;
	}
	if (Tok.StartsWith(TEXT("grew:")))     // where the town a station serves last finished a house
	{
		const FWbSite* St = Site(EWbSiteKind::Station, uint32(FCString::Atoi(*Tok.Mid(5))));
		const FWbTown* T = St ? Town(St->Town) : nullptr;
		if (!T || T->GrewTile.X < 0) { return false; }
		Out = FVector2D(T->GrewTile.X + 0.5, T->GrewTile.Y + 0.5);
		return true;
	}
	if (Tok.StartsWith(TEXT("site:")))
	{
		const uint32 Id = uint32(FCString::Atoi(*Tok.Mid(5)));
		for (const FWbSite& S : SitesV) { if (S.Kind != EWbSiteKind::Station && S.Id == Id) { Out = FVector2D((S.Tiles.Min.X + S.Tiles.Max.X) * 0.5, (S.Tiles.Min.Y + S.Tiles.Max.Y) * 0.5); return true; } }
		return false;
	}
	if (Tok.StartsWith(TEXT("plan:")))
	{
		// plan:<name> or plan:<name>+dx,dy (tiles)
		FString Name = Tok.Mid(5), Off;
		FVector2D D(0, 0);
		if (Name.Split(TEXT("+"), &Name, &Off))
		{
			FString Dx, Dy;
			if (Off.Split(TEXT(","), &Dx, &Dy)) { D = FVector2D(FCString::Atod(*Dx), FCString::Atod(*Dy)); }
		}
		const FVector2D* P = Plan.Find(Name);
		if (!P) { return false; }
		Out = *P + D;
		return true;
	}
	return false;
}

bool FWbChain::PlanLayout(FString& OutWhy, const FString& Prefix)
{
	// A second plan (`chain plan 2`: names 2a0, 2works, ...) takes a camp no station serves yet, clear of the first line.
	// A small line beside a camp, found on the map as it is (every part asked of the core with test()): station A
	// (one track, four long, W-E) within reach of the camp, track east to station B, a sawmill beside B, a depot beside
	// the line, and a free row for a bridge of four tiles head to head. Deterministic: camps in id order, the first layout that fits.
	if (Prefix.IsEmpty()) { Plan.Reset(); }
	const wbg::Core& C = Game->Core();
	auto Ok = [&C](const wbg::Cmd& X) { return C.test(X).ok; };
	auto Free = [&C](int32 X, int32 Y)
	{
		if (X < 1 || Y < 1 || X >= C.width() - 1 || Y >= C.height() - 1) { return false; }
		const wbg::Tile T = C.tile(X, Y);
		return !T.water && !T.taken() && !T.pieces && !T.station && !T.depot && !T.bridge_head && !T.tunnel_mouth;
	};
	auto FreeRect = [&](int32 X0, int32 Y0, int32 X1, int32 Y1) { for (int32 Y = Y0; Y <= Y1; ++Y) { for (int32 X = X0; X <= X1; ++X) { if (!Free(X, Y)) { return false; } } } return true; };
	const bool bChain = !bStandIn;
	for (const FWbSite& Camp : SitesV)
	{
		if (Camp.Kind != EWbSiteKind::Camp || Camp.Source != 0 || (!Prefix.IsEmpty() && Camp.bServed)) { continue; }
		const FIntRect Cf = Camp.Tiles;
		for (int32 Side = 0; Side < 4; ++Side)
		{
			// the line's row: below or above the camp, beside it or one row further out
			const int32 Y = Side < 2 ? Cf.Min.Y - 1 - Side : Cf.Max.Y + (Side - 2);
			for (int32 Xa : { Cf.Min.X - 1, Cf.Min.X - 2, Cf.Min.X })
			{
				for (int32 L : { 9, 11, 13 })
				{
					const int32 Xb = Xa + 4 + L;
					if (!FreeRect(Xa, Y, Xb + 3, Y)) { continue; }
					wbg::Cmd Sa; Sa.kind = wbg::CmdKind::BuildStation; Sa.x = Xa; Sa.y = Y; Sa.x1 = Xa + 3; Sa.y1 = Y; Sa.dir = 0;
					wbg::Cmd Sb = Sa; Sb.x = Xb; Sb.x1 = Xb + 3;
					wbg::Cmd Tr; Tr.kind = wbg::CmdKind::BuildTrack; Tr.x = Xa + 4; Tr.y = Y; Tr.x1 = Xb - 1; Tr.y1 = Y; Tr.piece = wbg::PieceWE;
					if (!Ok(Sa) || !Ok(Sb) || !Ok(Tr)) { continue; }
					// the sawmill beside B on the side away from the camp's row, the depot on the other side
					for (int32 Ws = 0; Ws < 2; ++Ws)
					{
						const int32 Wy0 = Ws == 0 ? Y + 1 : Y - 2;
						if (!FreeRect(Xb, Wy0, Xb + 2, Wy0 + 1)) { continue; }
						if (Cf.Intersect(FIntRect(Xb, Wy0, Xb + 3, Wy0 + 2))) { continue; }
						if (bChain)
						{
							wbg::Cmd W; W.kind = wbg::CmdKind::PlaceWorks; W.x = Xb; W.y = Wy0; W.dir = 0; W.target = 1;     /* the core's sawmill */
							if (!Ok(W)) { continue; }
						}
						const int32 Dy = Ws == 0 ? Y - 1 : Y + 1;
						int32 Dx = -1;
						for (int32 X = Xa + 5; X <= Xb - 3 && Dx < 0; ++X)
						{
							if (!Free(X, Dy) || Cf.Contains(FIntPoint(X, Dy))) { continue; }
							wbg::Cmd D; D.kind = wbg::CmdKind::BuildDepot; D.x = X; D.y = Dy; D.dir = uint8(Ws == 0 ? 3 : 2);
							if (Ok(D)) { Dx = X; }
						}
						if (Dx < 0) { continue; }
						// a bridge of four tiles in a free row further out on the depot's side
						FIntPoint Br(-1, -1);
						for (int32 Ry : { Dy + (Ws == 0 ? -2 : 2), Dy + (Ws == 0 ? -3 : 3) })
						{
							for (int32 X = Xa; X <= Xb && Br.X < 0; ++X)
							{
								if (!FreeRect(X, Ry, X + 3, Ry) || Cf.Intersect(FIntRect(X, Ry, X + 4, Ry + 1))) { continue; }
								wbg::Cmd Bc; Bc.kind = wbg::CmdKind::BuildBridge; Bc.x = X; Bc.y = Ry; Bc.x1 = X + 3; Bc.y1 = Ry;     // four tiles head to head: open from the start
								const wbg::Result Rb = C.test(Bc);
								if (Rb.ok || !Rb.missing.empty()) { Br = FIntPoint(X, Ry); }
							}
							if (Br.X >= 0) { break; }
						}
						Plan.Add(Prefix + TEXT("camp"), FVector2D((Cf.Min.X + Cf.Max.X) * 0.5, (Cf.Min.Y + Cf.Max.Y) * 0.5));
						Plan.Add(Prefix + TEXT("a0"), FVector2D(Xa + 0.5, Y + 0.5));
						Plan.Add(Prefix + TEXT("a1"), FVector2D(Xa + 3.5, Y + 0.5));
						Plan.Add(Prefix + TEXT("line0"), FVector2D(Xa + 4.5, Y + 0.5));
						Plan.Add(Prefix + TEXT("line1"), FVector2D(Xb - 0.5, Y + 0.5));
						Plan.Add(Prefix + TEXT("b0"), FVector2D(Xb + 0.5, Y + 0.5));
						Plan.Add(Prefix + TEXT("b1"), FVector2D(Xb + 3.5, Y + 0.5));
						// the pointer for the sawmill: the tile the Works tool centres a 3 x 2 on (min + (1, 0))
						Plan.Add(Prefix + TEXT("works"), FVector2D(Xb + 1.5, Wy0 + 0.5));
						// the depot: inside its tile, nearer the line (its doors face the nearest track)
						Plan.Add(Prefix + TEXT("depot"), FVector2D(Dx + 0.5, Dy + (Ws == 0 ? 0.8 : 0.2)));
						Plan.Add(Prefix + TEXT("mid"), FVector2D((Xa + Xb + 4) * 0.5, Y + 0.5));
						// n5-first: the track tool's click that joins the depot to the line (a corner on the tile in front of its
						// doors, towards station A): for a depot built before the line
						Plan.Add(Prefix + TEXT("depotjoin"), FVector2D(Dx + 0.25, Ws == 0 ? Y + 0.25 : Y + 0.75));
						if (Br.X >= 0) { Plan.Add(Prefix + TEXT("bridge0"), FVector2D(Br.X + 0.5, Br.Y + 0.5)); Plan.Add(Prefix + TEXT("bridge1"), FVector2D(Br.X + 3.5, Br.Y + 0.5)); }
						UE_LOG(LogWb, Display, TEXT("LogWb: chain plan: camp %u at %d,%d; stations %d..%d and %d..%d on row %d; sawmill at %d,%d; depot %d,%d; bridge %d,%d"),
							Camp.Id, Cf.Min.X, Cf.Min.Y, Xa, Xa + 3, Xb, Xb + 3, Y, Xb, Wy0, Dx, Dy, Br.X, Br.Y);
						return true;
					}
				}
			}
		}
	}
	OutWhy = TEXT("no camp with room for the line");
	return false;
}

bool FWbChain::PlanPair(FString& OutWhy)
{
	// Station A (W-E, four tiles) on a row beside camp I, track along that row towards camp J, a corner, track along
	// J's column into station B (S-N, four tiles) within reach of camp J, a depot beside the row's track. Every part
	// asked of the core (test); camps in id order, the first that fits.
	const wbg::Core& C = Game->Core();
	const int32 Reach = wbg::Core::reach();
	auto Ok = [&C](const wbg::Cmd& X) { return C.test(X).ok; };
	TArray<const FWbSite*> Camps;
	for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Source && S.Source == 0 && !S.bServed) { Camps.Add(&S); } }
	auto Gap = [](const FIntRect& A, const FIntRect& B)
	{
		const int32 Dx = FMath::Max3(0, B.Min.X - (A.Max.X - 1), A.Min.X - (B.Max.X - 1));
		const int32 Dy = FMath::Max3(0, B.Min.Y - (A.Max.Y - 1), A.Min.Y - (B.Max.Y - 1));
		return FMath::Max(Dx, Dy);
	};
	for (const FWbSite* Ci : Camps)
	{
		for (const FWbSite* Cj : Camps)
		{
			if (Ci == Cj) { continue; }
			const FIntRect Fi = Ci->Tiles, Fj = Cj->Tiles;
			const int32 Dir = (Fj.Min.X + Fj.Max.X) > (Fi.Min.X + Fi.Max.X) ? 1 : -1;
			for (int32 Ya : { Fi.Min.Y - 1, Fi.Max.Y, Fi.Min.Y - 2, Fi.Max.Y + 1 })
			{
				const int32 V = (Fj.Min.Y + Fj.Max.Y) > 2 * Ya ? 1 : -1;     // camp J north (1) or south (-1) of the row
				for (int32 Xa : { Fi.Min.X - 1, Fi.Min.X - 2, Fi.Min.X })
				{
					const int32 A0 = Xa, A1 = Xa + 3;
					for (int32 Xb : { Fj.Min.X - 1, Fj.Max.X, Fj.Min.X - 2, Fj.Max.X + 1 })
					{
						if (Dir > 0 ? Xb - A1 < 8 : A0 - Xb < 8) { continue; }
						if (FMath::Abs(Xb - Xa) > 44) { continue; }
						for (int32 K = 0; K < 8; ++K)
						{
							// B's four tiles along Xb, as near the row as reach allows
							const int32 B0 = V > 0 ? Fj.Min.Y - 4 - Reach + K : Fj.Max.Y + Reach - K;
							const int32 B1 = B0 + 3;
							if (V > 0 ? B0 < Ya + 3 : B1 > Ya - 3) { continue; }
							if (Gap(FIntRect(Xb, B0, Xb + 1, B1 + 1), Fj) > Reach) { continue; }
							if (FMath::Abs(B0 - Ya) > 30) { continue; }
							wbg::Cmd Sa; Sa.kind = wbg::CmdKind::BuildStation; Sa.x = A0; Sa.y = Ya; Sa.x1 = A1; Sa.y1 = Ya; Sa.dir = 0;
							wbg::Cmd Sb; Sb.kind = wbg::CmdKind::BuildStation; Sb.x = Xb; Sb.y = B0; Sb.x1 = Xb; Sb.y1 = B1; Sb.dir = 1;
							wbg::Cmd Tx; Tx.kind = wbg::CmdKind::BuildTrack; Tx.piece = wbg::PieceWE; Tx.y = Tx.y1 = Ya;
							if (Dir > 0) { Tx.x = A1 + 1; Tx.x1 = Xb - 1; } else { Tx.x = A0 - 1; Tx.x1 = Xb + 1; }
							wbg::Cmd Ty; Ty.kind = wbg::CmdKind::BuildTrack; Ty.piece = wbg::PieceSN; Ty.x = Ty.x1 = Xb;
							if (V > 0) { Ty.y = Ya + 1; Ty.y1 = B0 - 1; } else { Ty.y = B1 + 1; Ty.y1 = Ya - 1; }
							// the corner joins the row's side (W when the row comes from the west) and B's side (N or S)
							wbg::Cmd Tc; Tc.kind = wbg::CmdKind::BuildTrack; Tc.x = Tc.x1 = Xb; Tc.y = Tc.y1 = Ya;
							Tc.piece = Dir > 0 ? (V > 0 ? wbg::PieceNW : wbg::PieceSW) : (V > 0 ? wbg::PieceNE : wbg::PieceSE);
							if (!Ok(Sa) || !Ok(Sb) || !Ok(Tx) || !Ok(Ty) || !Ok(Tc)) { continue; }
							// station A must not reach camp J, nor B camp I (each is one camp's)
							if (Gap(FIntRect(A0, Ya, A1 + 1, Ya + 1), Fj) <= Reach || Gap(FIntRect(Xb, B0, Xb + 1, B1 + 1), Fi) <= Reach) { continue; }
							// a depot beside the row's track, its doors to the line
							FIntPoint Dp(-1, -1); int32 De = 3;
							for (int32 Side : { -1, 1 })
							{
								for (int32 X = FMath::Min(Tx.x, Tx.x1) + 1; X <= FMath::Max(Tx.x, Tx.x1) - 1 && Dp.X < 0; ++X)
								{
									wbg::Cmd D; D.kind = wbg::CmdKind::BuildDepot; D.x = X; D.y = Ya + Side; D.dir = uint8(Side < 0 ? 3 : 2);
									if (Fi.Contains(FIntPoint(X, Ya + Side)) || Fj.Contains(FIntPoint(X, Ya + Side))) { continue; }
									if (Ok(D)) { Dp = FIntPoint(X, Ya + Side); De = D.dir; }
								}
								if (Dp.X >= 0) { break; }
							}
							if (Dp.X < 0) { continue; }
							Plan.Add(TEXT("pcampa"), FVector2D((Fi.Min.X + Fi.Max.X) * 0.5, (Fi.Min.Y + Fi.Max.Y) * 0.5));
							Plan.Add(TEXT("pcampb"), FVector2D((Fj.Min.X + Fj.Max.X) * 0.5, (Fj.Min.Y + Fj.Max.Y) * 0.5));
							Plan.Add(TEXT("pa0"), FVector2D(A0 + 0.5, Ya + 0.5));
							Plan.Add(TEXT("pa1"), FVector2D(A1 + 0.5, Ya + 0.5));
							Plan.Add(TEXT("pline0"), FVector2D(Tx.x + 0.5, Ya + 0.5));
							Plan.Add(TEXT("pline1"), FVector2D(Tx.x1 + 0.5, Ya + 0.5));
							// the corner's click: in the quarter of the tile between the two sides it joins
							Plan.Add(TEXT("pcorner"), FVector2D(Xb + (Dir > 0 ? 0.25 : 0.75), Ya + (V > 0 ? 0.75 : 0.25)));
							Plan.Add(TEXT("pv0"), FVector2D(Xb + 0.5, Ty.y + 0.5));
							Plan.Add(TEXT("pv1"), FVector2D(Xb + 0.5, Ty.y1 + 0.5));
							Plan.Add(TEXT("pb0"), FVector2D(Xb + 0.5, B0 + 0.5));
							Plan.Add(TEXT("pb1"), FVector2D(Xb + 0.5, B1 + 0.5));
							Plan.Add(TEXT("pdepot"), FVector2D(Dp.X + 0.5, Dp.Y + (De == 3 ? 0.8 : 0.2)));
							Plan.Add(TEXT("pmid"), FVector2D((A0 + Xb) * 0.5, (Ya + B0) * 0.5));
							UE_LOG(LogWb, Display, TEXT("LogWb: chain plan pair: camps %u and %u; station A %d..%d row %d; corner %d,%d; station B column %d rows %d..%d; depot %d,%d"),
								Ci->Id, Cj->Id, A0, A1, Ya, Xb, Ya, Xb, B0, B1, Dp.X, Dp.Y);
							return true;
						}
					}
				}
			}
		}
	}
	OutWhy = TEXT("no two camps with room for a line between them");
	return false;
}

bool FWbChain::ScriptRun(const TArray<FString>& A, FString& OutError)
{
	if (ScriptRun3(A, OutError)) { return true; }     // step 4a: the third age's words first (WbChainScript3.cpp)
	if (A.Num() == 0) { return false; }
	const FString& C = A[0];
	const FString Arg = A.Num() > 1 ? A[1] : FString();
	if (C == TEXT("sandbox")) { Game->Action(Arg == TEXT("off") ? FName(TEXT("sandbox_off")) : FName(TEXT("sandbox_on"))); return true; }
	if (C == TEXT("action") && A.Num() > 1) { Game->Action(FName(*Arg)); return true; }
	if (C == TEXT("works") && Arg == TEXT("kind") && A.Num() > 2) { Game->Action(FName(*(TEXT("works_kind_") + A[2]))); return true; }
	if (C == TEXT("research") && A.Num() > 1)
	{
		if (Arg == TEXT("select") && A.Num() > 2) { Game->Action(FName(*(TEXT("research_select_") + A[2]))); }
		else if (Arg == TEXT("selectid") && A.Num() > 2) { for (const FWbNode& N : NodesV) { if (N.CoreId == uint32(FCString::Atoi(*A[2]))) { Game->Action(FName(*FString::Printf(TEXT("research_select_%d"), N.Index))); } } }     // step 3: by the core's id
		else if (Arg == TEXT("open")) { bResearchOpen = true; }
		else if (Arg == TEXT("close")) { bResearchOpen = false; }
		return true;
	}
	if (C == TEXT("way") && A.Num() > 2)
	{
		// 3d: `way STA STB` builds a line between two stations as the guide plans one (WayBetween), command by command;
		// scripts that need a long line laid without a mouse (smoke_demand's passenger and timber lines)
		FString Why;
		if (!ScriptWay(uint32(FCString::Atoi(*A[1])), uint32(FCString::Atoi(*A[2])), Why)) { OutError = Why; }
		return true;
	}
	if (C == TEXT("fixture") && A.Num() > 1)
	{
		// step 3: `fixture m11` loads the core's fixture save (step 2b's M11 game, five game minutes before its gate)
		const std::vector<uint8> B = wbg::Core::test_fixture(TCHAR_TO_UTF8(*Arg));
		const FString Path = FPaths::ProjectSavedDir() / FString::Printf(TEXT("fixture_%s.wbsave"), *Arg);
		if (B.empty() || !FFileHelper::SaveArrayToFile(TArrayView<const uint8>(B.data(), int32(B.size())), *Path) || !Game->LoadGame(Path)) { OutError = TEXT("fixture: no such fixture, or it did not load"); }
		return true;
	}
	if (C == TEXT("hook") && A.Num() > 2)
	{
		// step 3: the core's test hooks (scripts only, never in play): `hook grant GOOD N`, `hook open NODE` (a core id)
		if (Arg == TEXT("grant") && A.Num() > 3) { const int32 G = GoodIndex(FName(*A[2])); if (G < 0) { OutError = TEXT("hook grant: no such good"); } else { Game->Core().test_grant_stock(uint8(G), FCString::Atoi64(*A[3])); } }
		else if (Arg == TEXT("open")) { if (!Game->Core().test_open_node(uint32(FCString::Atoi(*A[2])))) { OutError = TEXT("hook open: refused"); } }
		else { OutError = TEXT("hook grant GOOD N | hook open NODE"); }
		return true;
	}
	if (C == TEXT("turn") && A.Num() > 1)
	{
		// step 3: `turn stage [AGE]` plays the turn of an age's event without the core turning (the interface's and
		// the world's staging, filming before the core's turn exists: the towns' inner rings re-dress as the core would);
		// `turn skip` is the player's Esc
		if (Arg == TEXT("stage")) { TurnBegin(A.Num() > 2 ? FCString::Atoi(*A[2]) : 1, false); }
		else if (Arg == TEXT("skip")) { TurnSkip(); }
		else { OutError = TEXT("turn stage [AGE] | turn skip"); }
		return true;
	}
	if (C == TEXT("fullload") && A.Num() > 3)
	{
		wbg::Cmd X; X.kind = wbg::CmdKind::SetFullLoad; X.id = uint32(FCString::Atoi(*A[1])); X.index = FCString::Atoi(*A[2]); X.flag = A[3] != TEXT("off");
		const wbg::Result R = Game->Exec(X);
		Game->Tools().LastExec = R; Game->Tools().bLastExecOk = R.ok;
		return true;
	}
	if (C == TEXT("newmap_player") && Game->GetWarmup())
	{
		// the player's New map (the title's and the Esc menu's): the loading screen, the map, the first view as the player gets
		// it. newmap_player [SEED] (none: a seed from the clock, as the menu does)
		const uint64 Seed = A.Num() > 1 ? FCString::Strtoui64(*A[1], nullptr, 10) : uint64(FDateTime::UtcNow().GetTicks() % 1000000007ull);
		UE_LOG(LogWb, Display, TEXT("LogWb: script: the player's New map, seed %llu"), (unsigned long long)Seed);
		Game->GetWarmup()->Begin(Seed, true);
		return true;
	}
	// ---- 2b ----
	if (C == TEXT("warp")) { ScriptWarp = FMath::Clamp(FCString::Atoi(*Arg), 1, 4000); return true; }     // warp N: the clock N times Normal (1: off)
	if (C == TEXT("savegame") && A.Num() > 1)     // savegame slot N | auto | quick | autosave on|off
	{
		FString Why;
		if (Arg == TEXT("slot") && A.Num() > 2) { if (!SaveTo(FName(*(TEXT("slot_") + A[2])), &Why)) { OutError = Why; } }
		else if (Arg == TEXT("auto")) { if (!SaveTo(TEXT("auto_0"), &Why)) { OutError = Why; } }
		else if (Arg == TEXT("quick")) { Game->Action(TEXT("save_quick")); }
		else if (Arg == TEXT("autosave") && A.Num() > 2) { Game->Action(A[2] == TEXT("off") ? FName(TEXT("save_auto_off")) : FName(TEXT("save_auto_on"))); }
		else if (Arg == TEXT("name") && A.Num() > 3) { SetSaveName(FCString::Atoi(*A[2]), A[3].Replace(TEXT("_"), TEXT(" "))); }
		return true;
	}
	if (C == TEXT("loadgame") && A.Num() > 1)     // loadgame slot N | auto N | latest
	{
		FString Why;
		const FName Id = Arg == TEXT("latest") ? FName(TEXT("latest")) : FName(*(Arg + TEXT("_") + (A.Num() > 2 ? A[2] : FString(TEXT("0")))));
		if (!LoadFrom(Id, &Why)) { OutError = Why; }
		return true;
	}
	if (C == TEXT("loadfile") && A.Num() > 1)     // n5-first: loadfile PATH: a .wbsave anywhere (a feedback note's), into the game
	{
		if (!Game->LoadGame(Arg)) { OutError = TEXT("the save was refused"); return true; }
		Game->EnterGame();
		return true;
	}
	if (C == TEXT("loadhex") && A.Num() > 1)     // loadhex NAME: a save kept as hex text in Content/Data (an older build's)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *(Wb::DataDir() / Arg))) { OutError = TEXT("no such file"); return true; }
		TArray<uint8> Bytes;
		TArray<FString> Lines;
		Text.ParseIntoArrayLines(Lines);
		auto Nib = [](TCHAR Ch) { return uint8(Ch <= TEXT('9') ? Ch - TEXT('0') : (Ch | 0x20) - TEXT('a') + 10); };
		for (const FString& L : Lines)
		{
			if (L.StartsWith(TEXT("#"))) { continue; }
			for (int32 i = 0; i + 1 < L.Len(); i += 2) { Bytes.Add(uint8(Nib(L[i]) << 4 | Nib(L[i + 1]))); }
		}
		const FString File = Wb::OutDir() / TEXT("saves") / TEXT("from_hex.wbsave");
		if (!FFileHelper::SaveArrayToFile(Bytes, *File) || !Game->LoadGame(File)) { OutError = TEXT("the save was refused"); return true; }
		Game->EnterGame();
		return true;
	}
	if (C == TEXT("chain") && Arg == TEXT("offghost") && A.Num() > 2)
	{
		// step 3 round 2: `chain offghost N`: the guide's station ghost moved N tiles across its platform (a newcomer's
		// station placed beside where the game meant), its two ends as plan:off0 and plan:off1 for a drag
		if (GuideV.CmdKind != int32(wbg::CmdKind::BuildStation)) { OutError = TEXT("chain offghost: no station ghost"); return true; }
		const int32 N = FCString::Atoi(*A[2]);
		const FIntRect& R = GuideV.CmdTiles;
		const bool bX = R.Width() >= R.Height();     // the platform runs along x
		// (the side where the core takes it: away from the works, a road, the water)
		FIntPoint Off = bX ? FIntPoint(0, N) : FIntPoint(N, 0);
		for (const int32 Tn : { N, -N, N + 1, -(N + 1) })
		{
			const FIntPoint O = bX ? FIntPoint(0, Tn) : FIntPoint(Tn, 0);
			wbg::Cmd Cm; Cm.kind = wbg::CmdKind::BuildStation; Cm.x = GuideV.CmdX + O.X; Cm.y = GuideV.CmdY + O.Y; Cm.x1 = GuideV.CmdX1 + O.X; Cm.y1 = GuideV.CmdY1 + O.Y; Cm.dir = uint8(GuideV.CmdDir);
			if (Game->Core().test(Cm).ok) { Off = O; break; }
		}
		const FIntPoint P0 = R.Min + Off, P1 = R.Max - FIntPoint(1, 1) + Off;
		Plan.Add(TEXT("off0"), FVector2D(P0.X + 0.5, P0.Y + 0.5));
		Plan.Add(TEXT("off1"), FVector2D(P1.X + 0.5, P1.Y + 0.5));
		return true;
	}
	if (C == TEXT("chain") && Arg == TEXT("viaduct") && A.Num() > 2)
	{
		// step 3: `chain viaduct LEN`: a place for a brick viaduct LEN tiles head to head, over a river or water where one
		// is (its piers then show), asked of the core as the map stands; plan:via0 and plan:via1 are its heads
		const wbg::Core& Cc = Game->Core();
		const int32 Len = FMath::Clamp(FCString::Atoi(*A[2]), 3, 64);
		int32 Best = -1; FIntPoint Ba(0, 0), Bb(0, 0);
		for (int32 Y = 2; Y < Cc.height() - 2; ++Y)
		{
			for (int32 X = 2; X < Cc.width() - 2; ++X)
			{
				for (int32 Ax = 0; Ax < 2; ++Ax)
				{
					const FIntPoint Ha(X, Y), Hb = Ax == 0 ? FIntPoint(X + Len - 1, Y) : FIntPoint(X, Y + Len - 1);
					if (Hb.X >= Cc.width() - 1 || Hb.Y >= Cc.height() - 1) { continue; }
					int32 Wet = 0;
					for (int32 K = 1; K < Len - 1; ++K) { const wbg::Tile T = Cc.tile(Ax == 0 ? X + K : X, Ax == 0 ? Y : Y + K); Wet += T.river || T.water ? 1 : 0; }
					if (Wet <= Best) { continue; }
					wbg::Cmd B; B.kind = wbg::CmdKind::BuildBridge; B.x = Ha.X; B.y = Ha.Y; B.x1 = Hb.X; B.y1 = Hb.Y; B.bridge_kind = 1;
					const wbg::Result R = Cc.test(B);
					if (!R.ok && R.missing.empty()) { continue; }
					Best = Wet; Ba = Ha; Bb = Hb;
				}
			}
		}
		if (Best < 0) { OutError = TEXT("chain viaduct: no place"); return true; }
		Plan.Add(TEXT("via0"), FVector2D(Ba.X + 0.5, Ba.Y + 0.5));
		Plan.Add(TEXT("via1"), FVector2D(Bb.X + 0.5, Bb.Y + 0.5));
		UE_LOG(LogWb, Display, TEXT("LogWb: script: a viaduct of %d from %d,%d to %d,%d (%d tiles over water)"), Len, Ba.X, Ba.Y, Bb.X, Bb.Y, Best);
		return true;
	}
	if (C == TEXT("chain") && Arg == TEXT("plan") && A.Num() > 2 && A[2] == TEXT("pair"))
	{
		FString Why;
		if (!PlanPair(Why)) { OutError = Why; }
		return true;
	}
	if (C == TEXT("chain") && Arg == TEXT("plan"))
	{
		FString Why;
		if (!PlanLayout(Why, A.Num() > 2 ? A[2] : FString())) { OutError = Why; }
		return true;
	}
	if (C == TEXT("chain") && Arg == TEXT("cam") && A.Num() > 2 && Game->GetRig())
	{
		// chain cam <place> [yaw] [tiles]: the camera over a camp:, works: or plan: place
		FVector2D P;
		FVector E;
		if (A[2].StartsWith(TEXT("train:")) && Game->GetTrains() && Game->GetTrains()->EnginePos(uint32(FCString::Atoi(*A[2].Mid(6))), E)) { const FVector M = Wb::ToMap(E); P = FVector2D(M.X, M.Y); }
		else if (!ScriptTile(A[2], P)) { OutError = TEXT("no such place"); return true; }
		Game->GetRig()->Place(P, A.Num() > 3 ? FCString::Atod(*A[3]) : -40.0, A.Num() > 4 ? FCString::Atod(*A[4]) : 24.0);
		return true;
	}
	return false;
}

bool FWbChain::ScriptExpect(const TArray<FString>& A, bool& bOk, FString& Found) const
{
	if (ScriptExpect3(A, bOk, Found)) { return true; }     // step 4a
	if (ScriptExpectD(A, bOk, Found)) { return true; }     // 3d
	const FString W = A.Num() > 1 ? A[1] : FString();
	auto S = [&](int32 k) { return A.Num() > k ? A[k] : FString(); };
	auto I = [&](int32 k) { return A.Num() > k ? FCString::Atoi(*A[k]) : 0; };
	if (W == TEXT("stock"))     // expect stock GOOD OP N
	{
		const int64 V = StockOf(ScriptGood(*this, S(2)));
		bOk = Compare(V, S(3), I(4)); Found = FString::Printf(TEXT("%lld"), (long long)V);
		return true;
	}
	if (W == TEXT("turn"))     // step 3: expect turn on|skipped|t|houses|sources|towns|age|serial OP N
	{
		const FString K = S(2);
		const double V = K == TEXT("on") ? (TurnV.bOn ? 1 : 0) : K == TEXT("skipped") ? (TurnV.bSkipped ? 1 : 0) : K == TEXT("t") ? TurnV.T : K == TEXT("houses") ? TurnV.Houses.Num()
			: K == TEXT("sources") ? TurnV.Sources.Num() : K == TEXT("towns") ? TurnV.Towns.Num() : K == TEXT("age") ? TurnV.Age : K == TEXT("serial") ? double(TurnV.Serial) : -1.0;
		bOk = Compare(int64(V), S(3), I(4)); Found = FString::Printf(TEXT("%.2f"), V);
		return true;
	}
	if (W == TEXT("cue"))     // step 3: expect cue NAME OP N (a named sound asked for, made or not yet)
	{
		const int32 V = UWbAudio::CueCount(S(2));
		bOk = Compare(V, S(3), I(4)); Found = FString::FromInt(V);
		return true;
	}
	if (W == TEXT("age_now"))     // step 3: expect age_now OP N (the age being played: 1 the first)
	{
		bOk = Compare(AgeV + 1, S(2), I(3)); Found = FString::FromInt(AgeV + 1);
		return true;
	}
	if (W == TEXT("camps_min") || W == TEXT("works") || W == TEXT("works_min"))
	{
		int32 N = 0;
		for (const FWbSite& X : SitesV) { N += (W == TEXT("camps_min") ? X.Kind == EWbSiteKind::Camp && X.Source == 0 : X.Kind == EWbSiteKind::Works) ? 1 : 0; }
		bOk = W == TEXT("works") ? N == I(2) : N >= I(2); Found = FString::FromInt(N);
		return true;
	}
	if (W == TEXT("waiting"))     // expect waiting camp|works|station ID-or-index GOOD OP N (camp/works: the n-th; station: its id)
	{
		const EWbSiteKind K = S(2) == TEXT("camp") ? EWbSiteKind::Camp : S(2) == TEXT("works") ? EWbSiteKind::Works : EWbSiteKind::Station;
		const FWbSite* Site = nullptr;
		if (K == EWbSiteKind::Station) { Site = this->Site(K, uint32(I(3))); }
		else { int32 n = 0; for (const FWbSite& X : SitesV) { if (X.Kind == K && (K != EWbSiteKind::Camp || X.Source == 0) && n++ == I(3)) { Site = &X; break; } } }
		int32 V = 0;
		if (Site) { for (const FWbGoodCount& G : Site->Waiting) { if (G.Good == ScriptGood(*this, S(4))) { V = G.Count; } } }
		bOk = Site && Compare(V, S(5), I(6)); Found = Site ? FString::FromInt(V) : TEXT("no such place");
		return true;
	}
	if (W == TEXT("load"))     // expect load TRAIN GOOD OP N: aboard the whole train
	{
		const FWbTrainCargo T = TrainCargo(uint32(I(2)));
		int32 V = 0;
		for (const FWbGoodCount& G : T.Totals) { if (G.Good == ScriptGood(*this, S(3))) { V = G.Count; } }
		bOk = T.Train && Compare(V, S(4), I(5)); Found = FString::FromInt(V);
		return true;
	}
	if (W == TEXT("cost"))     // expect cost free | expect cost GOOD OP N: the preview's cost
	{
		const FWbCost& P = PreviewCostV;
		if (S(2) == TEXT("free")) { bOk = P.bValid && P.bFree; Found = P.bValid ? (P.bFree ? TEXT("free") : TEXT("costs")) : TEXT("no preview"); return true; }
		int32 V = 0;
		for (const FWbGoodCount& G : P.Needs) { if (G.Good == ScriptGood(*this, S(2))) { V = G.Count; } }
		bOk = P.bValid && Compare(V, S(3), I(4)); Found = P.bValid ? FString::FromInt(V) : TEXT("no preview");
		return true;
	}
	if (W == TEXT("missing"))     // expect missing GOOD: the preview is short of that good
	{
		bool bHas = false; int32 V = 0;
		for (const FWbGoodCount& G : PreviewCostV.Missing) { if (G.Good == ScriptGood(*this, S(2))) { bHas = true; V = G.Count; } }
		bOk = bHas; Found = bHas ? FString::Printf(TEXT("%d short"), V) : TEXT("not short");
		return true;
	}
	if (W == TEXT("locked") || W == TEXT("unlocked"))     // expect locked ACTION_ID
	{
		const FWbLock L = Lock(FName(*S(2)));
		bOk = W == TEXT("locked") ? L.bLocked : !L.bLocked; Found = L.bLocked ? FString::Printf(TEXT("locked by %s"), *L.Node.ToString()) : TEXT("open");
		return true;
	}
	if (W == TEXT("node"))     // expect node N ready|selected|open|later
	{
		const FWbNode* N = NodesV.IsValidIndex(I(2)) ? &NodesV[I(2)] : nullptr;
		bOk = N && S(3) == StateName(N->State); Found = N ? StateName(N->State) : TEXT("no such node");
		return true;
	}
	if (W == TEXT("selected")) { bOk = SelectedV == I(2); Found = FString::FromInt(SelectedV); return true; }
	// ---- step 3 ----
	if (W == TEXT("nodeid"))     // expect nodeid CORE_ID ready|selected|open|later (by the core's id: 4 Brick and stone, 12 Brick towns ...)
	{
		const FWbNode* N = nullptr;
		for (const FWbNode& X : NodesV) { if (X.CoreId == uint32(I(2))) { N = &X; } }
		bOk = N && S(3) == StateName(N->State); Found = N ? StateName(N->State) : TEXT("no such node");
		return true;
	}
	if (W == TEXT("deedid"))     // step 3: expect deedid NODE_ID DEED done|open (a node's deed done or not)
	{
		const FWbNode* N = nullptr;
		for (const FWbNode& X : NodesV) { if (X.CoreId == uint32(I(2))) { N = &X; } }
		const FWbDeed* Dd = N && N->Deeds.IsValidIndex(I(3)) ? &N->Deeds[I(3)] : nullptr;
		bOk = Dd && Dd->bDone == (S(4) == TEXT("done")); Found = Dd ? FString::Printf(TEXT("%d / %d"), Dd->Have, Dd->Need) : TEXT("no such deed");
		return true;
	}
	if (W == TEXT("selectedid")) { const FWbNode* N = SelectedNode(); bOk = N && N->CoreId == uint32(I(2)); Found = N ? FString::FromInt(int32(N->CoreId)) : TEXT("none"); return true; }     // expect selectedid CORE_ID
	if (W == TEXT("research_page")) { bOk = Compare(ResearchPage() + 1, S(2), I(3)); Found = FString::FromInt(ResearchPage() + 1); return true; }     // expect research_page OP N (1: page I)
	if (W == TEXT("redressed"))     // expect redressed: every village or larger has houses of the second age
	{
		const wbg::Core& Cc = Game->Core();
		int32 Towns = 0, With = 0;
		for (const FWbTown& T : TownsV)
		{
			if (T.Tier < EWbTownTier::Village) { continue; }
			++Towns;
			bool bAny = false;
			for (int32 Y = T.Tiles.Min.Y; Y <= T.Tiles.Max.Y && !bAny; ++Y) { for (int32 X = T.Tiles.Min.X; X <= T.Tiles.Max.X && !bAny; ++X) { if (X >= 0 && Y >= 0 && X < Cc.width() && Y < Cc.height() && Cc.tile(X, Y).house) { const wbg::House H = Cc.house(X, Y); bAny = H.town == T.Id && H.age >= 2; } } }
			With += bAny ? 1 : 0;
		}
		bOk = Towns > 0 && With == Towns; Found = FString::Printf(TEXT("%d of %d villages or larger"), With, Towns);
		return true;
	}
	if (W == TEXT("lasttrain"))     // step 3: expect lasttrain len OP N | lasttrain at INDEX KIND (the newest train's vehicles)
	{
		const wbg::Core& Cc = Game->Core();
		// the train of the last command (a buy makes or changes it; the core may give a new train a freed id)
		wbg::TrainInfo Last = Game->Tools().LastExec.train ? Cc.train(Game->Tools().LastExec.train) : wbg::TrainInfo();
		if (!Last.id && Game->Panel == EWbPanel::Depot)     // (a wagon bought names no train: the longest in the open depot)
		{
			for (uint32 T : Cc.trains_in_depot(Game->PanelId)) { const wbg::TrainInfo Ti = Cc.train(T); if (Ti.vehicles.size() > Last.vehicles.size()) { Last = Ti; } }
		}
		const int32 N = int32(Last.vehicles.size());
		if (S(2) == TEXT("len")) { bOk = Compare(N, S(3), I(4)); Found = FString::FromInt(N); return true; }
		const int32 At = I(3);
		const int32 K = At >= 0 && At < N ? int32(Last.vehicles[At]) : -1;
		bOk = K == I(4); Found = FString::FromInt(K);
		return true;
	}
	if (W == TEXT("viaduct_piers"))     // step 3: expect viaduct_piers OP N (piers of every viaduct)
	{
		const wbg::Core& Cc = Game->Core();
		int32 N = 0, V = 0;
		for (const wbg::Bridge& B : Cc.bridges()) { if (B.kind == 1) { ++V; N += int32(Cc.bridge_view(B.id).piers.size()); } }
		bOk = V > 0 && Compare(N, S(2), I(3)); Found = FString::Printf(TEXT("%d piers on %d viaducts"), N, V);
		return true;
	}
	if (W == TEXT("ghostkind")) { bOk = GuideV.bGhost && GuideV.GhostKind == I(2); Found = GuideV.bGhost ? FString::FromInt(GuideV.GhostKind) : TEXT("no ghost"); return true; }     // expect ghostkind CORE_KIND (6 brickworks, 7 steelworks)
	if (W == TEXT("lacksgood"))     // step 3: expect lacksgood works:N|KIND GOOD 0|1 (the n-th works lacks the good: its chip's well red)
	{
		int32 Nth = FCString::Atoi(*S(2).Mid(6)); const FWbSite* Ws = nullptr;
		if (S(2).StartsWith(TEXT("works:"))) { for (const FWbSite& X : SitesV) { if (X.Kind == EWbSiteKind::Works && Nth-- == 0) { Ws = &X; } } }
		else { for (const FWbSite& X : SitesV) { if (X.Kind == EWbSiteKind::Works && X.KindId == FName(*S(2))) { Ws = &X; } } }     // by its kind: steelworks
		const int32 G = ScriptGood(*this, S(3));
		const bool b = Ws && Ws->Lacks.Contains(G);
		bOk = b == (I(4) != 0); Found = Ws ? FString::Printf(TEXT("stall %d, lacks %d goods"), int32(Ws->Stall), Ws->Lacks.Num()) : TEXT("no such works");
		return true;
	}
	if (W == TEXT("deed"))     // expect deed NODE INDEX OP N: its progress
	{
		const FWbNode* N = NodesV.IsValidIndex(I(2)) ? &NodesV[I(2)] : nullptr;
		const FWbDeed* D = N && N->Deeds.IsValidIndex(I(3)) ? &N->Deeds[I(3)] : nullptr;
		bOk = D && Compare(D->Have, S(4), I(5)); Found = D ? FString::Printf(TEXT("%d of %d"), D->Have, D->Need) : TEXT("no such deed");
		return true;
	}
	if (W == TEXT("sandbox")) { bOk = bSandbox == (S(2) != TEXT("off")); Found = bSandbox ? TEXT("on") : TEXT("off"); return true; }
	if (W == TEXT("news_min")) { bOk = NewsV.Num() >= I(2); Found = FString::FromInt(NewsV.Num()); return true; }
	if (W == TEXT("news"))     // expect news arrival|node|crash|wait|depot|made
	{
		static const TCHAR* Names[] = { TEXT("arrival"), TEXT("node"), TEXT("crash"), TEXT("wait"), TEXT("depot"), TEXT("made"), TEXT("crawl"), TEXT("coal"), TEXT("town"), TEXT("starved"), TEXT("age"), TEXT("woke"), TEXT("stuck") };
		bOk = false;
		for (const FWbNews& N : NewsV) { if (S(2) == Names[FMath::Clamp(int32(N.Kind), 0, 12)]) { bOk = true; } }
		Found = FString::Printf(TEXT("%d news"), NewsV.Num());
		return true;
	}
	if (W == TEXT("fullload")) { const FWbOrderFlags F = OrderFlags(uint32(I(2)), I(3)); bOk = F.bFullLoad == (I(4) != 0); Found = F.bFullLoad ? TEXT("1") : TEXT("0"); return true; }
	if (W == TEXT("landings_min")) { const int32 N = Game->GetChainDraw() ? Game->GetChainDraw()->Landings : 0; bOk = N >= I(2); Found = FString::FromInt(N); return true; }
	if (W == TEXT("node_events_min")) { const int32 N = Game->GetChainDraw() ? Game->GetChainDraw()->NodeEvents : 0; bOk = N >= I(2); Found = FString::FromInt(N); return true; }
	if (W == TEXT("plan")) { bOk = Plan.Contains(S(2) + TEXT("works")); Found = bOk ? TEXT("planned") : TEXT("no plan"); return true; }
	if (W == TEXT("standin")) { bOk = bStandIn == (S(2) != TEXT("off")); Found = bStandIn ? TEXT("stand-in") : TEXT("the core's chain"); return true; }
	if (W == TEXT("lit_min")) { int32 N = 0; for (const FWbSite& X : SitesV) { N += X.bLit ? 1 : 0; } bOk = N >= I(2); Found = FString::FromInt(N); return true; }
	if (W == TEXT("camp_in_view"))
	{
		// a camp's middle on the screen, inside the view's middle 90 percent
		bOk = false;
		for (const FWbSite& X : SitesV)
		{
			if (X.Kind != EWbSiteKind::Camp || !Game->GetRig()) { continue; }
			FVector2f Px;
			if (Game->GetRig()->Project(X.Anchor, Px) && Px.X > Game->ViewSize.X * 0.05f && Px.X < Game->ViewSize.X * 0.95f && Px.Y > Game->ViewSize.Y * 0.05f && Px.Y < Game->ViewSize.Y * 0.95f) { bOk = true; }
		}
		Found = bOk ? TEXT("a camp in view") : TEXT("no camp in view");
		return true;
	}
	if (W == TEXT("reach")) { const bool b = Game->GetChainDraw() && Game->GetChainDraw()->IsReachShown(); bOk = b == (S(2) != TEXT("off")); Found = b ? TEXT("shown") : TEXT("hidden"); return true; }
	if (W == TEXT("default_materials_max"))
	{
		// expect default_materials_max N: drawn things whose material is missing or falls back to the engine's default
		// (the grey checker): at most N. Each is logged with its owner and mesh.
		int32 Bad = 0;
		const UMaterial* Def = UMaterial::GetDefaultMaterial(MD_Surface);
		for (TActorIterator<AActor> It(Game->GetWorld()); It; ++It)
		{
			TInlineComponentArray<UPrimitiveComponent*> Prims(*It);
			for (UPrimitiveComponent* P : Prims)
			{
				if (!P || !P->IsRegistered() || !P->IsVisible()) { continue; }
				if (const UInstancedStaticMeshComponent* Ism = Cast<UInstancedStaticMeshComponent>(P)) { if (Ism->GetInstanceCount() == 0) { continue; } }
				else if (const UProceduralMeshComponent* Pm = Cast<UProceduralMeshComponent>(P)) { if (Pm->GetNumSections() == 0) { continue; } }
				else if (!Cast<UStaticMeshComponent>(P)) { continue; }
				const UProceduralMeshComponent* Pm = Cast<UProceduralMeshComponent>(P);
				for (int32 i = 0; i < P->GetNumMaterials(); ++i)
				{
					// a procedural mesh's empty or hidden section draws nothing, whatever its material
					if (Pm) { const FProcMeshSection* Sec = const_cast<UProceduralMeshComponent*>(Pm)->GetProcMeshSection(i); if (!Sec || !Sec->bSectionVisible || Sec->ProcVertexBuffer.Num() == 0) { continue; } }
					const UMaterialInterface* M = P->GetMaterial(i);
					if (M && M->GetMaterial() != Def) { continue; }
					++Bad;
					const UStaticMeshComponent* Sm = Cast<UStaticMeshComponent>(P);
					UE_LOG(LogWb, Warning, TEXT("LogWb: default material drawn: %s / %s slot %d (%s)"), *It->GetName(), *P->GetName(), i, Sm && Sm->GetStaticMesh() ? *Sm->GetStaticMesh()->GetName() : TEXT("-"));
				}
			}
		}
		bOk = Bad <= I(2); Found = FString::FromInt(Bad);
		return true;
	}
	if (W == TEXT("pulse")) { bOk = PulseV == FName(*S(2)); Found = PulseV.ToString(); return true; }
	// ---- n5-first: trains in trouble, the first chain ----
	if (W == TEXT("trouble"))     // expect trouble TRAIN none|stuck|nothing|route [GOOD]
	{
		static const TCHAR* Kinds[] = { TEXT("none"), TEXT("stuck"), TEXT("nothing"), TEXT("route") };
		const FWbTrainTrouble* T = TroublesV.Find(uint32(I(2)));
		const int32 K = T ? int32(T->Kind) : 0;
		const FWbGood* Gg = T ? Good(T->Good) : nullptr;
		bOk = S(3) == Kinds[FMath::Clamp(K, 0, 3)] && (S(4).IsEmpty() || (Gg && (Gg->Id == FName(*S(4)) || FString::FromInt(Gg->Index) == S(4))));
		Found = FString::Printf(TEXT("%s%s, good %s, cure works %d at station %u, wagon %d, %d aboard"), Kinds[FMath::Clamp(K, 0, 3)], T && T->bShown ? TEXT(" (shown)") : TEXT(""), Gg ? *Gg->Id.ToString() : TEXT("-"),
			T ? T->CureWorksKind : -1, T ? T->CureStation : 0, T ? int32(T->CureWagon) : -1, T ? T->Aboard : 0);
		return true;
	}
	if (W == TEXT("first"))     // expect first on|off: the first chain is being led (the goal card's row)
	{
		FString Links;
		for (int32 i = 0; i < GuideV.Links.Num(); ++i) { Links += FString::Printf(TEXT("%s%s%s%s "), *GuideV.Links[i].Id.ToString(), GuideV.Links[i].bDone ? TEXT("+") : TEXT("-"), GuideV.Links[i].bTrouble ? TEXT("!") : TEXT(""), i == GuideV.Present ? TEXT("*") : TEXT("")); }
		bOk = GuideV.bFirst == (S(2) == TEXT("on"));
		Found = FString::Printf(TEXT("%s, done %d, step %s: %s"), GuideV.bFirst ? TEXT("on") : TEXT("off"), bFirstDone ? 1 : 0, *GuideV.Step.ToString(), *Links);
		return true;
	}
	if (W == TEXT("present"))     // expect present LINK: the goal card's present link
	{
		const FName P = GuideV.Links.IsValidIndex(GuideV.Present) ? GuideV.Links[GuideV.Present].Id : NAME_None;
		bOk = P == FName(*S(2)); Found = P.ToString();
		return true;
	}
	if (W == TEXT("ghost"))     // expect ghost on|off [STATION]: the guide's ghost of a works (beside that station)
	{
		bOk = GuideV.bGhost == (S(2) != TEXT("off")) && (S(3).IsEmpty() || GuideV.GhostStation == uint32(I(3)));
		Found = GuideV.bGhost ? FString::Printf(TEXT("kind %d at %d,%d turn %d beside station %u"), GuideV.GhostKind, GuideV.GhostX, GuideV.GhostY, GuideV.GhostTurn, GuideV.GhostStation) : FString(TEXT("none"));
		return true;
	}
	if (W == TEXT("cmdghost"))     // expect cmdghost station|track|depot|none (round 2), or hint: the dotted line
	{
		const FString Want = S(2);
		bOk = Want == TEXT("hint") ? GuideV.bHintLine : Want == TEXT("none") ? GuideV.CmdKind == 0 : GuideV.CmdGhost == FName(*Want);
		Found = FString::Printf(TEXT("%s %d,%d-%d,%d%s"), *GuideV.CmdGhost.ToString(), GuideV.CmdX, GuideV.CmdY, GuideV.CmdX1, GuideV.CmdY1, GuideV.bHintLine ? TEXT(" (a dotted line)") : TEXT(""));
		return true;
	}
	if (W == TEXT("glow"))     // expect glow ID: the guide points at that panel button or tile
	{
		bOk = GuideV.Glow.Contains(FName(*S(2))) || GuideV.Tile == FName(*S(2)) || GuideV.Button == FName(*S(2));
		FString All = GuideV.Button.ToString() + TEXT(" ") + GuideV.Tile.ToString();
		for (const FName& G : GuideV.Glow) { All += TEXT(" ") + G.ToString(); }
		Found = All;
		return true;
	}
	// ---- 2b: the first age ----
	// s3c: the log. expect log KEY open|done|any; expect log_has WORDS... (a line containing them); expect log_open_min N;
	// expect research_news N (the research button's count, at least N)
	if (W == TEXT("log"))
	{
		const FWbLogLine* Ln = nullptr;
		for (const FWbLogLine& X : LogV) { if (X.Key == S(2)) { Ln = &X; } }
		const FString Want = S(3);
		bOk = Ln && (Want == TEXT("any") || (Want == TEXT("done")) == Ln->bDone);
		Found = Ln ? FString::Printf(TEXT("%s: %s"), Ln->bDone ? TEXT("done") : TEXT("open"), *Ln->Text) : TEXT("no such line");
		return true;
	}
	if (W == TEXT("log_has"))
	{
		TArray<FString> Words(A.GetData() + 2, FMath::Max(0, A.Num() - 2));
		const FString Want = FString::Join(Words, TEXT(" "));
		bOk = false; Found = TEXT("no line has it");
		for (const FWbLogLine& X : LogV) { if (X.Text.Contains(Want)) { bOk = true; Found = X.Text; } }
		return true;
	}
	// s3c-c: expect log_hasnt WORDS... (no line has them: "runs again" while the train waits); expect log_reopened_max N
	// (lines that went from done back to open, at most N: the flip the newcomer saw ten times)
	if (W == TEXT("log_hasnt"))
	{
		TArray<FString> Words(A.GetData() + 2, FMath::Max(0, A.Num() - 2));
		const FString Want = FString::Join(Words, TEXT(" "));
		bOk = true; Found = TEXT("no line has it");
		for (const FWbLogLine& X : LogV) { if (X.Text.Contains(Want)) { bOk = false; Found = X.Text; } }
		return true;
	}
	if (W == TEXT("log_reopened_max")) { bOk = LogReopenedV <= I(2); Found = FString::FromInt(LogReopenedV); return true; }
	if (W == TEXT("log_open_min")) { int32 N = 0; for (const FWbLogLine& X : LogV) { N += X.bDone ? 0 : 1; } bOk = N >= I(2); Found = FString::Printf(TEXT("%d open"), N); return true; }
	if (W == TEXT("research_news")) { bOk = ResearchNewsV >= I(2); Found = FString::FromInt(ResearchNewsV); return true; }
	if (W == TEXT("guide_not")) { TArray<FString> No; S(2).ParseIntoArray(No, TEXT(",")); bOk = !No.Contains(GuideV.Step.ToString()); Found = GuideV.Step.ToString(); return true; }     // s3b-game-c: expect guide_not A,B,...
	if (W == TEXT("guide")) { bOk = GuideV.Step == FName(*S(2)); Found = FString::Printf(TEXT("%s (button %s, %d rings)"), *GuideV.Step.ToString(), *GuideV.Button.ToString(), GuideV.Rings.Num()); return true; }
	if (W == TEXT("scenery_people_min")) { bOk = SceneryPeopleEvents >= I(2); Found = FString::FromInt(SceneryPeopleEvents); return true; }     // expect scenery_people_min N
	if (W == TEXT("rings_tiles_max"))     // expect rings_tiles_max N: no guide ring wider than N tiles (playtest 2b finding 12)
	{
		int32 M = 0;
		for (const FWbGuideRing& R : GuideV.Rings) { M = FMath::Max(M, FMath::Max(R.Tiles.Width(), R.Tiles.Height())); }
		bOk = M <= I(2); Found = FString::Printf(TEXT("%d tiles (%d rings)"), M, GuideV.Rings.Num());
		return true;
	}
	if (W == TEXT("eta"))     // expect eta DEED OP MINUTES: the selected node's deed, minutes left at the present rate (-1 unknown)
	{
		const FWbNode* N = SelectedNode();
		const FWbDeed* D = N && N->Deeds.IsValidIndex(I(2)) ? &N->Deeds[I(2)] : nullptr;
		const int64 V = D ? int64(FMath::RoundToInt(D->MinutesLeft)) : -2;
		bOk = D && Compare(V, S(3), I(4));
		Found = D ? FString::Printf(TEXT("%.1f min (%.1f a minute, %d of %d, %s)"), D->MinutesLeft, D->PerMinute, D->Have, D->Need, D->bCounts ? TEXT("counts by itself") : TEXT("does not count by itself")) : TEXT("no such deed");
		return true;
	}
	if (W == TEXT("rings_min")) { bOk = GuideV.Rings.Num() >= I(2); Found = FString::FromInt(GuideV.Rings.Num()); return true; }
	if (W == TEXT("age")) { const bool b = Game->Core().age_rules(); bOk = S(2) == TEXT("done") ? bAgeDone : S(2) == TEXT("on") ? b : S(2) == TEXT("off") ? !b : !bAgeDone; Found = !b ? TEXT("step 2a's rules") : bAgeDone ? TEXT("done") : TEXT("open"); return true; }
	if (W == TEXT("sources"))     // expect sources pit|mine OP N [asleep|awake|served]
	{
		const int32 Src = S(2) == TEXT("mine") ? 2 : S(2) == TEXT("pit") ? 1 : S(2) == TEXT("clay") ? 3 : 0;     // step 3: clay pits
		int32 N = 0;
		for (const FWbSite& X : SitesV)
		{
			if (X.Kind != EWbSiteKind::Source || X.Source != Src) { continue; }
			N += S(5).IsEmpty() || (S(5) == TEXT("asleep") && X.bDormant) || (S(5) == TEXT("awake") && !X.bDormant) || (S(5) == TEXT("served") && X.bServed) ? 1 : 0;
		}
		bOk = Compare(N, S(3), I(4)); Found = FString::FromInt(N);
		return true;
	}
	if (W == TEXT("crawling")) { bOk = Compare(CrawlingV.Num(), S(2), I(3)); Found = FString::FromInt(CrawlingV.Num()); return true; }     // expect crawling OP N
	if (W == TEXT("crawl")) { const bool b = IsCrawling(uint32(I(2))); bOk = b == (I(3) != 0); Found = b ? TEXT("crawls") : TEXT("runs freely"); return true; }     // expect crawl TRAIN 0|1
	if (W == TEXT("burns")) { const FWbTrainCargo T = TrainCargo(uint32(I(2))); bOk = T.bBurns == (I(3) != 0); Found = FString::Printf(TEXT("%s, %.0f a minute"), T.bBurns ? TEXT("burns") : TEXT("burns nothing"), T.BurnPerMinute); return true; }
	if (W == TEXT("strip"))     // expect strip GOOD locked|open|low|ok
	{
		const int32 G = ScriptGood(*this, S(2));
		const FWbStockChip* Chip = nullptr;
		for (const FWbStockChip& X : StockV) { if (X.Good == G) { Chip = &X; } }
		const FString Is = !Chip ? FString(TEXT("no chip")) : Chip->bLocked ? FString(TEXT("locked")) : Chip->bLow ? FString(TEXT("low")) : FString(TEXT("open"));
		bOk = Chip && (S(3) == Is || (S(3) == TEXT("ok") && Is == TEXT("open")) || (S(3) == TEXT("open") && Is == TEXT("low")));
		Found = Is;
		return true;
	}
	if (W == TEXT("towns_min")) { bOk = TownsV.Num() >= I(2); Found = FString::FromInt(TownsV.Num()); return true; }
	if (W == TEXT("town"))     // expect town ID houses|tier|waiting|sites|served|arrived|pace OP N
	{
		const FWbTown* T = Town(uint32(I(2)));
		const int64 V = !T ? 0 : S(3) == TEXT("houses") ? T->Houses : S(3) == TEXT("tier") ? int32(T->Tier) : S(3) == TEXT("waiting") ? T->Waiting : S(3) == TEXT("sites") ? T->Sites.Num()
			: S(3) == TEXT("served") ? (T->bServed ? 1 : 0) : S(3) == TEXT("arrived") ? T->Arrived : S(3) == TEXT("pace") ? T->Pace : S(3) == TEXT("left") ? T->Left : 0;
		bOk = T && Compare(V, S(4), I(5)); Found = T ? FString::Printf(TEXT("%s: %lld"), *T->Name, (long long)V) : TEXT("no such town");
		return true;
	}
	if (W == TEXT("want"))     // expect want TOWN GOOD open|locked | expect want TOWN GOOD got OP N
	{
		const FWbTown* T = Town(uint32(I(2)));
		const FWbTownWant* Wt = nullptr;
		if (T) { for (const FWbTownWant& X : T->Wants) { if (X.Good == ScriptGood(*this, S(3))) { Wt = &X; } } }
		if (S(4) == TEXT("got")) { bOk = Wt && Compare(Wt->Got, S(5), I(6)); Found = Wt ? FString::Printf(TEXT("%lld"), (long long)Wt->Got) : TEXT("no such want"); }
		else { bOk = Wt && Wt->bOpen == (S(4) == TEXT("open")); Found = !Wt ? TEXT("no such want") : Wt->bOpen ? TEXT("open") : TEXT("locked"); }
		return true;
	}
	if (W == TEXT("gate_events_min")) { const int32 N = Game->GetChainDraw() ? Game->GetChainDraw()->GateEvents : 0; bOk = N >= I(2); Found = FString::FromInt(N); return true; }
	if (W == TEXT("woke_events_min")) { const int32 N = Game->GetChainDraw() ? Game->GetChainDraw()->WokeEvents : 0; bOk = N >= I(2); Found = FString::FromInt(N); return true; }
	if (W == TEXT("houses_settled_min")) { const int32 N = Game->GetScenery() ? Game->GetScenery()->HousesSettled : 0; bOk = N >= I(2); Found = FString::FromInt(N); return true; }
	if (W == TEXT("houses_built")) { bOk = Compare(HousesBuilt, S(2), I(3)); Found = FString::FromInt(HousesBuilt); return true; }
	if (W == TEXT("sites_begun")) { bOk = Compare(SitesBegun, S(2), I(3)); Found = FString::FromInt(SitesBegun); return true; }
	if (W == TEXT("passengers")) { const FWbSite* St = Site(EWbSiteKind::Station, uint32(I(2))); bOk = St && Compare(St->Passengers, S(3), I(4)); Found = St ? FString::Printf(TEXT("%d of %d, town %u"), St->Passengers, St->PassengerCap, St->Town) : TEXT("no such station"); return true; }
	if (W == TEXT("lacks"))     // expect lacks WORKS_N GOOD | expect lacks WORKS_N none
	{
		const FWbSite* St = nullptr; int32 n = 0;
		for (const FWbSite& X : SitesV) { if (X.Kind == EWbSiteKind::Works && n++ == I(2)) { St = &X; } }
		FString Is;
		if (St) { for (int32 G : St->Lacks) { const FWbGood* Gd = Good(G); Is += (Is.IsEmpty() ? TEXT("") : TEXT(",")) + (Gd ? Gd->Id.ToString() : FString(TEXT("?"))); } }
		if (Is.IsEmpty()) { Is = TEXT("none"); }
		bOk = St && (S(3) == Is || Is.Contains(S(3))); Found = St ? Is : FString(TEXT("no such works"));
		return true;
	}
	if (W == TEXT("working"))     // expect working WORKS_N 0|1
	{
		const FWbSite* St = nullptr; int32 n = 0;
		for (const FWbSite& X : SitesV) { if (X.Kind == EWbSiteKind::Works && n++ == I(2)) { St = &X; } }
		bOk = St && St->bWorking == (I(3) != 0); Found = !St ? TEXT("no such works") : St->bWorking ? TEXT("working") : TEXT("standing");
		return true;
	}
	if (W == TEXT("goods_events_min")) { bOk = int64(GoodsSeq) >= I(2); Found = FString::Printf(TEXT("%llu"), (unsigned long long)GoodsSeq); return true; }
	if (W == TEXT("goods_event"))     // expect goods_event made|loaded|unloaded|spent|refund|burned|delivered|boarded|alighted [GOOD]: one in the list
	{
		static const TCHAR* Names[] = { TEXT("made"), TEXT("loaded"), TEXT("unloaded"), TEXT("spent"), TEXT("refund"), TEXT("burned"), TEXT("delivered"), TEXT("boarded"), TEXT("alighted") };
		// since the map began (each with a tile on the map), not only the last 96 in the list
		int32 Count = 0;
		const int32 G = S(3).IsEmpty() ? -1 : ScriptGood(*this, S(3));
		for (const auto& KV : GoodsEventCounts) { if (S(2) == Names[FMath::Clamp(KV.Key / 256, 0, 8)] && (G < 0 || KV.Key % 256 == G)) { Count += KV.Value; } }
		bOk = Count > 0;
		Found = FString::Printf(TEXT("%d such events"), Count);
		return true;
	}
	if (W == TEXT("world_event"))     // expect world_event node|gate|works|woke|site|house|tier|crawl|fed|saved|started|stopped
	{
		static const TCHAR* Names[] = { TEXT("node"), TEXT("gate"), TEXT("works"), TEXT("woke"), TEXT("site"), TEXT("house"), TEXT("tier"), TEXT("crawl"), TEXT("fed"), TEXT("saved"), TEXT("started"), TEXT("stopped") };
		bOk = false;
		for (const FWbWorldEvent& E : WorldEventsV) { if (S(2) == Names[FMath::Clamp(int32(E.Kind), 0, 11)]) { bOk = true; } }
		Found = FString::Printf(TEXT("%d events in the list"), WorldEventsV.Num());
		return true;
	}
	if (W == TEXT("save"))     // expect save ID used|empty|picture|latest
	{
		const FWbSaveSlot* Sl = Save(FName(*S(2)));
		const FString Is = !Sl ? FString(TEXT("no such slot")) : !Sl->bUsed ? FString(TEXT("empty")) : FString::Printf(TEXT("used%s%s, %s, %d trains, %d of %d nodes"), Sl->PictureFile.IsEmpty() ? TEXT("") : TEXT(", picture"),
			Sl->bLatest ? TEXT(", latest") : TEXT(""), *Sl->Name, Sl->Trains, Sl->NodesOpen, Sl->NodesTotal);
		bOk = Sl && (S(3) == TEXT("empty") ? !Sl->bUsed : S(3) == TEXT("picture") ? Sl->bUsed && !Sl->PictureFile.IsEmpty() : S(3) == TEXT("latest") ? Sl->bUsed && Sl->bLatest : Sl->bUsed);
		Found = Is;
		return true;
	}
	if (W == TEXT("continue")) { const bool b = CanContinue(); bOk = b == (S(2) != TEXT("off")); Found = b ? FString::Printf(TEXT("the latest is %s"), *LatestSave()->Id.ToString()) : FString(TEXT("no save")); return true; }
	if (W == TEXT("vehicle"))     // expect vehicle KIND locked|open|burns
	{
		const FWbVehicleInfo* V = Vehicle(uint8(I(2)));
		bOk = V && (S(3) == TEXT("locked") ? V->bLocked : S(3) == TEXT("burns") ? V->bBurns : !V->bLocked);
		Found = !V ? FString(TEXT("no such kind")) : FString::Printf(TEXT("%s: %s%s"), *V->Id.ToString(), V->bLocked ? TEXT("locked") : TEXT("open"), V->bBurns ? TEXT(", burns") : TEXT(""));
		return true;
	}
	return false;
}

bool FWbChain::ScriptUntil(const FString& What, uint32 A, int32 N, bool& bMet) const
{
	if (ScriptUntil3(What, A, N, bMet)) { return true; }     // step 4a
	if (ScriptUntilD(What, A, N, bMet)) { return true; }     // 3d
	if (What == TEXT("trouble")) { const FWbTrainTrouble* T = TroublesV.Find(A); bMet = T ? (T->bShown && int32(T->Kind) == N) : N == 0; return true; }     // n5-first: until trouble TRAIN KIND SEC (0 none, 1 stuck, 2 nothing, 3 route)
	if (What == TEXT("aboard")) { const FWbTrainCargo T = TrainCargo(A); int32 V = 0; for (const FWbGoodCount& G : T.Totals) { V += G.Count; } bMet = V <= N; return true; }     // n5-first: until aboard TRAIN N SEC (at most N aboard)
	if (What == TEXT("stock")) { bMet = StockOf(int32(A)) >= N; return true; }
	if (What == TEXT("made")) { const int32 G = int32(A); int64 V = 0; for (const FWbSite& Sx : SitesV) { if (Sx.Kind == EWbSiteKind::Works) { for (const FWbGoodCount& Mk : Sx.Makes) { if (Mk.Good == G) { V += Sx.Made; } } } } bMet = V >= N; return true; }     // step 3: until made GOOD_INDEX N SEC (made by the works)
	if (What == TEXT("agenow")) { bMet = AgeV + 1 >= int32(A); return true; }     // step 3: until agenow AGE 0 SEC (the age being played reached AGE)
	if (What == TEXT("load"))
	{
		const FWbTrainCargo T = TrainCargo(A);
		int32 V = 0;
		for (const FWbGoodCount& G : T.Totals) { V += G.Count; }
		bMet = V >= N;
		return true;
	}
	if (What == TEXT("unload"))     // until unload TRAIN 0 SEC: the train carries nothing
	{
		const FWbTrainCargo T = TrainCargo(A);
		int32 V = 0;
		for (const FWbGoodCount& G : T.Totals) { V += G.Count; }
		bMet = T.Train && V == 0;
		return true;
	}
	if (What == TEXT("waiting"))
	{
		const FWbSite* S = Site(EWbSiteKind::Station, A);
		int32 V = 0;
		if (S) { for (const FWbGoodCount& G : S->Waiting) { V += G.Count; } }
		bMet = V >= N;
		return true;
	}
	if (What == TEXT("node")) { bMet = NodesV.IsValidIndex(int32(A)) && NodesV[A].State == EWbNodeState::Open; return true; }
	// ---- 2b ----
	if (What == TEXT("nodeid")) { bMet = false; for (const FWbNode& X : NodesV) { if (X.CoreId == A && X.State == EWbNodeState::Open) { bMet = true; } } return true; }     // until nodeid CORE_ID 0 SEC
	if (What == TEXT("crawl")) { bMet = IsCrawling(A) == (N != 0); return true; }     // until crawl TRAIN 0|1 SEC
	if (What == TEXT("houses")) { const FWbTown* T = Town(A); bMet = T && T->Houses >= N; return true; }     // until houses TOWN N SEC
	if (What == TEXT("built")) { bMet = HousesBuilt >= N; return true; }     // until built 0 N SEC: houses built by all towns
	if (What == TEXT("sites")) { bMet = BuildSitesV.Num() >= N; return true; }     // until sites 0 N SEC: building sites standing now
	// until begun 0 N SEC: building sites begun since this map was started or loaded (a site already standing in a loaded
	// save does not count: the count starts at the load)
	if (What == TEXT("begun")) { bMet = SitesBegun >= N; return true; }
	if (What == TEXT("carried")) { int64 V = 0; for (const FWbTown& T : TownsV) { V += T.Arrived; } bMet = V >= N; return true; }     // until carried 0 N SEC
	if (What == TEXT("people")) { const FWbSite* S = Site(EWbSiteKind::Station, A); bMet = S && S->Passengers >= N; return true; }     // until people STATION N SEC
	if (What == TEXT("age")) { bMet = bAgeDone; return true; }
	if (What == TEXT("lacks") || What == TEXT("working"))     // until lacks WORKS_N COUNT SEC: it lacks that many inputs; until working WORKS_N 0|1 SEC
	{
		int32 n = 0;
		bMet = false;
		for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Works && n++ == int32(A)) { bMet = What == TEXT("lacks") ? S.Lacks.Num() == N && !S.bWorking : S.bWorking == (N != 0); } }
		return true;
	}
	if (What == TEXT("pictures")) { bMet = PicturesWritten >= N; return true; }     // until pictures 0 N SEC
	if (What == TEXT("camplogs"))     // until camplogs N_TH COUNT SEC: the n-th camp's pile
	{
		int32 n = 0;
		bMet = false;
		for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Camp && S.Source == 0 && n++ == int32(A)) { bMet = S.Waiting.Num() && S.Waiting[0].Count >= N; } }
		return true;
	}
	return false;
}

bool FWbChain::FrameCamp(const UWbGame* Game, const FVector2D& Near, FVector2D& InOutBest, double* InOutYawDeg)
{
	// 2a: a newcomer finds a camp without being told what one is: the first view holds one (and its chip), with the
	// town beside it when both fit the view (about 40 tiles across)
	if (!Game) { return false; }
	const wbg::Core& C = Game->Core();
	double BestD = 1e18;
	FVector2D Camp(0, 0);
	// 3b (rule 25): on a map with works on it, the core's start camp, and its start sawmill beside it in the view (it
	// stands where "the town" would: both across the screen)
	FVector2D NearUse = Near;
	if (C.works_map() && C.start_camp())
	{
		for (const wbg::WorksInfo& W : C.works())
		{
			if (W.id == C.start_works()) { NearUse = FVector2D(W.x + W.w * 0.5, W.y + W.h * 0.5); }
		}
		for (const wbg::WorksInfo& W : C.works())
		{
			if (W.id == C.start_camp()) { Camp = FVector2D(W.x + W.w * 0.5, W.y + W.h * 0.5); BestD = 0.0; }
		}
	}
	for (const wbg::WorksInfo& W : C.works())
	{
		if (BestD == 0.0) { break; }
		if (W.kind != 0) { continue; }
		const FVector2D P(W.x + W.w * 0.5, W.y + W.h * 0.5);
		// a camp near the map's edge would put the edge in the first view: those only when there is no other
		const double Edge = FMath::Min(FMath::Min(P.X, C.width() - P.X), FMath::Min(P.Y, C.height() - P.Y));
		const double D = FVector2D::DistSquared(P, Near) + (Edge < 16.0 ? 1e6 : 0.0);
		if (D < BestD) { BestD = D; Camp = P; }
	}
	if (BestD > 1e17) { return false; }
	if (BestD == 0.0)
	{
		// s3b-game-c1 (the blind tester, two maps of two: the camp under the bar's right end, or neither camp nor sawmill
		// in view): on a works map the start camp stands in the middle of the screen, nudged a little toward its sawmill
		// (at most 4 tiles); the camera turns as it was. The sawmill comes into view by the first line's glide.
		InOutBest = Camp + (NearUse - Camp).GetClampedToMaxSize(FWbTune::Get().F(TEXT("first.view_nudge_tiles"), 4.0f));
		InOutBest.X = FMath::Clamp(InOutBest.X, 10.0, C.width() - 10.0);
		InOutBest.Y = FMath::Clamp(InOutBest.Y, 10.0, C.height() - 10.0);
		UE_LOG(LogWb, Display, TEXT("LogWb: first view: the start camp at %.0f,%.0f in the middle (its sawmill %.0f tiles away)"), Camp.X, Camp.Y, FVector2D::Distance(Camp, NearUse));
		return true;
	}
	const FVector2D D = Camp - NearUse;
	const double Share = FWbTune::Get().F(TEXT("first.camp_share_tiles"), 24.0f);
	InOutBest = D.Size() <= Share ? NearUse + D * 0.5 : Camp - D.GetSafeNormal() * FMath::Min(6.0, D.Size() * 0.25);
	// both in view: the camera turned so the camp and the town lie across the screen (the wide way), the turn nearest
	// the one it had
	if (InOutYawDeg && D.Size() <= Share && D.Size() > 2.0)
	{
		double BestYaw = *InOutYawDeg, BestDiff = 1e9;
		for (const FVector2D Dir : { FVector2D(-D.Y, D.X), FVector2D(D.Y, -D.X) })
		{
			const double Yaw = FMath::RoundToDouble(FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, Dir.X)) / 15.0) * 15.0;
			const double Diff = FMath::Abs(FMath::FindDeltaAngleDegrees(*InOutYawDeg, Yaw));
			if (Diff < BestDiff) { BestDiff = Diff; BestYaw = Yaw; }
		}
		*InOutYawDeg = BestYaw;
	}
	InOutBest.X = FMath::Clamp(InOutBest.X, 16.0, C.width() - 16.0);
	InOutBest.Y = FMath::Clamp(InOutBest.Y, 16.0, C.height() - 16.0);
	UE_LOG(LogWb, Display, TEXT("LogWb: first view: the camp at %.0f,%.0f, %.0f tiles from the town"), Camp.X, Camp.Y, D.Size());
	return true;
}
