// n5-first (2026-11-23 evening): what the first chain and a train in trouble look like (WbChainFirst.cpp fills them).
//   - the goal card's chain: camp, station, train, station, sawmill, timber as a row of pictures over the goal card;
//     a link that stands is ticked, the present one ringed in teal with a small chevron over it, a link that stands
//     but does not do its part carries the red mark; "go there" at its end moves the camera;
//   - the cue on the next button: a steady teal ring and a small chevron bobbing over it (the breath alone was missed);
//   - a train that cannot do its job: a round mark over its engine in the world (the good it is about, the red "!"),
//     the same on its card; a click leads to the cure.
// Pictures, not words: a hover is a name.
#include "Ui/WbHud.h"
#include "Ui/WbPanels.h"
#include "Ui/WbUiLang.h"
#include "WbCamera.h"
#include "WbChain.h"
#include "WbChainDraw.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbCover.h"
#include "WbTools.h"
#include "WbTrains.h"
#include "WbTune.h"

namespace
{
	FString TroubleLine(const FWbTrainTrouble& T)
	{
		const TCHAR* What = T.Kind == EWbTrouble::StuckGoods ? TEXT("nowhere to unload") : T.Kind == EWbTrouble::NothingToCarry ? TEXT("nothing to load") : TEXT("no route");
		return FString::Printf(TEXT("Train %u: %s"), T.Train, What);
	}
	const TCHAR* LinkName(FName Id)
	{
		if (Id == TEXT("camp")) { return TEXT("Camp"); }
		if (Id == TEXT("train")) { return TEXT("Log train"); }
		if (Id == TEXT("works")) { return TEXT("Sawmill"); }
		if (Id == TEXT("timber")) { return TEXT("Timber"); }
		return TEXT("Station");
	}
}

void FWbHud::GuideCue(const FWbRect& R, float Radius, int32 Index, bool bChevron)
{
	// the next button, plain but unmistakable: a soft glow, a steady teal ring and a small chevron bobbing over it
	const FWbLook& L = D.L;
	const float B = 0.5f + 0.5f * FMath::Sin(float(Now) * 2.0f * PI / 1.4f + float(Index) * 1.1f);
	const float Rd = Radius >= 0.0f ? Radius : GWbTicket ? 2.0f : L.RadiusWell;     // n5-ticket: round the label's cut corners
	for (FWbShadowLayer Layer : L.PulseGlow) { Layer.C = Layer.C.MulA(0.55f + 0.45f * B); D.Shadow(R, Layer, Rd); }
	D.Stroke(R.Inset(-3.0f), L.Accent.WithA(0.9f), Rd + 3.0f, 2.0f, false);
	(void)B;
	// 3b: the one sign: the pin, its tip on the button's top edge (none on a tile in a grid: it would sit on the one above)
	if (!bChevron) { return; }
	Pin(FVector2f(R.X + R.W * 0.5f, R.Y - 2.0f), Index);
}

namespace
{
	/** 3b (M14): what each guide step is for, at most five words, never what to click. Dutch through
	 * WbT (Content/Ui/Lang/nl_3b_guide.txt). The table is the status file's (the notes of step 3b). */
	FString WbCaptionFor(const FWbGuide& Gd, const FWbChain& Ch, bool bWorksMap)
	{
		static const TMap<FName, const TCHAR*> Captions = {
			{ TEXT("serve_camp"), TEXT("Logs load here") }, { TEXT("place_sawmill"), TEXT("Logs become planks here") },
			{ TEXT("serve_works"), TEXT("The sawmill takes logs here") }, { TEXT("lay_track"), TEXT("Trains need a way") },
			{ TEXT("build_depot"), TEXT("Trains are bought here") }, { TEXT("buy_train"), TEXT("An engine pulls the wagons") },
			{ TEXT("add_wagons"), TEXT("Wagons carry the logs") }, { TEXT("set_orders"), TEXT("Where the train goes") },
			{ TEXT("cure_orders"), TEXT("A train needs two stops") }, { TEXT("start_train"), TEXT("Send it on its way") }, { TEXT("copy_waits"), TEXT("The copy waits here") }, { TEXT("undo_station"), TEXT("Too far away: undo it") }, { TEXT("start_copy"), TEXT("Send the copy out") },
			{ TEXT("first_wait"), TEXT("Planks pay for building") }, { TEXT("second_train"), TEXT("More trains, more planks") },
			{ TEXT("cure_works"), TEXT("These logs need a sawmill") }, { TEXT("cure_to_depot"), TEXT("Wrong wagons: to the depot") },
			{ TEXT("cure_wagons"), TEXT("Wagons that fit the load") }, { TEXT("signal_line"), TEXT("Signals keep trains apart") },
			{ TEXT("second_camp"), TEXT("More camps, more logs") }, { TEXT("serve_pit"), TEXT("Coal loads here") },
			{ TEXT("coal_train"), TEXT("Coal feeds the engines") }, { TEXT("serve_mine"), TEXT("Ore loads here") },
			{ TEXT("ore_train"), TEXT("Ore for the ironworks") }, { TEXT("place_ironworks"), TEXT("Ore and coal make iron") },
			{ TEXT("feed_ironworks_ore"), TEXT("The ironworks needs ore") }, { TEXT("feed_ironworks_coal"), TEXT("The ironworks needs coal") },
			{ TEXT("serve_town"), TEXT("People board here") }, { TEXT("link_towns"), TEXT("People travel between towns") },
			{ TEXT("passenger_train"), TEXT("Coaches carry the people") }, { TEXT("grow_town"), TEXT("Goods make towns grow") },
			{ TEXT("more_stations"), TEXT("Reach more places") }, { TEXT("wait_faster"), TEXT("This speeds up the goal") },
			{ TEXT("choose_node"), TEXT("Choose what comes next") }, { TEXT("serve_clay"), TEXT("Clay loads here") },
			{ TEXT("place_brickworks"), TEXT("Clay becomes bricks here") }, { TEXT("clay_train"), TEXT("Clay for the brickworks") },
			{ TEXT("bricks_to_town"), TEXT("Bricks make towns grow") }, { TEXT("place_steelworks"), TEXT("Iron and coal make steel") },
			{ TEXT("iron_train"), TEXT("Iron for the steelworks") }, { TEXT("feed_steelworks_coal"), TEXT("The steelworks needs coal") },
			// step 4a (the notes of step 4a-third-age section 11; Dutch in nl_4_age3.txt)
			{ TEXT("serve_oil"), TEXT("Oil comes up here") }, { TEXT("oil_train"), TEXT("Diesel runs the new engines") },
			{ TEXT("buy_wagtail"), TEXT("A diesel needs no coal") }, { TEXT("cement"), TEXT("Clay and coal make cement") },
			{ TEXT("feed_cement_coal"), TEXT("Coal is missing here") }, { TEXT("feed_cement_clay"), TEXT("Clay is missing here") },
			{ TEXT("cement_to_town"), TEXT("Cement builds modern towns") },
		};
		if (Gd.Step == FName(TEXT("wait_goods")))
		{
			// the wait: the good it waits for coming in (its name: the stock's own word)
			// a whole sentence per good (each language's own verb and order)
			static const TMap<FName, const TCHAR*> Coming = {
				{ TEXT("timber"), TEXT("Planks are coming in") }, { TEXT("logs"), TEXT("Logs are coming in") }, { TEXT("coal"), TEXT("Coal is coming in") },
				{ TEXT("iron_ore"), TEXT("Ore is coming in") }, { TEXT("iron"), TEXT("Iron is coming in") }, { TEXT("clay"), TEXT("Clay is coming in") },
				{ TEXT("bricks"), TEXT("Bricks are coming in") }, { TEXT("steel"), TEXT("Steel is coming in") },
				{ TEXT("diesel"), TEXT("Diesel is coming in") }, { TEXT("cement"), TEXT("Cement is coming in") },     // step 4a
			};
			const FWbGood* G = Ch.Good(Gd.PayGood);
			const TCHAR* const* C = G ? Coming.Find(G->Id) : nullptr;
			return WbT(C ? *C : TEXT("Goods coming in"));
		}
		// 3b (rule 25): on a map with works on it the first line's sawmill stands there: what it is
		if (Gd.Step == FName(TEXT("serve_camp")))
		{
			// s3b-game-c1: the caption belongs to the source pinned (a clay pit said "Logs load here")
			for (const FWbGuideRing& R : Gd.Rings)
			{
				if (R.Kind != FName(TEXT("source"))) { continue; }
				for (const FWbSite& S : Ch.Sites())
				{
					if (S.Kind != EWbSiteKind::Source || S.Id != R.Id) { continue; }
					if (S.Source == 3) { return WbT(TEXT("Clay loads here")); }
					if (S.Source == 1) { return WbT(TEXT("Coal loads here")); }
					if (S.Source == 2) { return WbT(TEXT("Ore loads here")); }
				}
				break;
			}
		}
		if (Gd.Step == FName(TEXT("serve_works")))
		{
			// s3b-game-c1: the caption belongs to the works pinned (a brickworks after the turn said the sawmill's line)
			FName Kind = TEXT("sawmill");
			for (const FWbGuideRing& R : Gd.Rings) { if (R.Kind == FName(TEXT("works"))) { for (const FWbSite& S : Ch.Sites()) { if (S.Kind == EWbSiteKind::Works && S.Id == R.Id) { Kind = S.KindId; } } } }
			if (Kind == FName(TEXT("brickworks"))) { return WbT(TEXT("Clay becomes bricks here")); }
			if (Kind == FName(TEXT("steelworks"))) { return WbT(TEXT("Iron and coal make steel")); }
			if (Kind == FName(TEXT("ironworks"))) { return WbT(TEXT("Ore and coal make iron")); }
			if (bWorksMap && Gd.LineNo == 1) { return WbT(TEXT("Planks are made here")); }
		}
		if (const TCHAR* const* C = Captions.Find(Gd.Step)) { return WbT(*C); }
		return FString();
	}
}

void FWbHud::FirstRow()
{
	FirstRowRect = FWbRect();
	const FWbGuide& Gd = Game->Chain().Guide();
	if (!Gd.bFirst || Gd.Links.Num() == 0 || Game->Chain().IsSandbox() || !Game->InGame()) { return; }
	const FWbLook& L = D.L;
	const float Ps = 40.0f, As = 14.0f, Gap = 5.0f, Pad = 10.0f, Bs = 30.0f;
	const int32 N = Gd.Links.Num();
	const FString Cap = WbCaptionFor(Gd, Game->Chain(), Game->Core().works_map());
	const float CapH = Cap.IsEmpty() ? 0.0f : 24.0f;     // 3b: the caption under the row
	// s3b-game-c (the blind tester: nothing tied the chain to its purpose): the row ends in what the chain pays for, the
	// selected research node's picture with the count of its deed in the chain's good (52 / 240)
	const FWbNode* Nd = Game->Chain().SelectedNode();
	const FWbDeed* Dd = nullptr;
	if (Nd && Nd->State != EWbNodeState::Open)
	{
		const FWbChainLink& Last = Gd.Links.Last();
		for (const FWbDeed& X : Nd->Deeds) { const FWbGood* G = X.Good >= 0 ? Game->Chain().Good(X.Good) : nullptr; if (!Dd && G && G->Picture == Last.Picture) { Dd = &X; } }
		if (!Dd) { for (const FWbDeed& X : Nd->Deeds) { if (!Dd && !X.bDone && X.Need > 0) { Dd = &X; } } }
	}
	const float NodeW = Dd ? As + 2.0f * Gap + Ps + 18.0f : 0.0f;
	const float Wd = Pad * 2.0f + N * Ps + (N - 1) * (As + 2.0f * Gap) + 12.0f + Bs + NodeW, Ht = Ps + 2.0f * Pad + 6.0f + CapH + (Dd ? 12.0f : 0.0f);
	const float Bottom = GoalRect.W > 0.0f ? GoalRect.Y - 10.0f : H - L.BarBottom - 150.0f;
	const FWbRect R(L.Margin - 6.0f, FMath::RoundToFloat(Bottom - Ht), Wd, Ht);
	FirstRowRect = R;
	const FWbArrive Arrive(D, WbKey(TEXT("first_row"), 1), R, EWbArrive::FromLeft);
	D.Card(R);
	Panes.Add(R);
	float Cx = R.X + Pad;
	const float Py = R.Y + Pad + 3.0f;
	for (int32 i = 0; i < N; ++i)
	{
		const FWbChainLink& Lk = Gd.Links[i];
		if (i > 0)
		{
			// the arrow between two links: teal when both stand
			const bool bOn = Gd.Links[i - 1].bDone && Lk.bDone;
			D.IconBold(FName(TEXT("arrow_right")), Cx + Gap, Py + (Ps - As) * 0.5f, As, bOn ? L.Accent : L.Ink3, 0.5f);
			Cx += As + 2.0f * Gap;
		}
		const FWbRect Pr(Cx, Py, Ps, Ps);
		const bool bPresent = i == Gd.Present;
		if (bPresent)
		{
			// the present link: a teal ring round it and the chevron over it
			const float B = 0.5f + 0.5f * FMath::Sin(float(Now) * 2.0f * PI / 1.4f);
			const float Rp = GWbTicket ? 2.5f : 8.0f;     // n5-ticket: the present link's ring cut square, as a punched ticket
			D.Fill(Pr.Inset(-4.0f), L.AccentWash, Rp);
			D.Stroke(Pr.Inset(-4.0f), L.Accent.WithA(0.7f + 0.3f * B), Rp, 2.0f, false);
		}
		const bool bStands = Lk.bDone || Lk.bTrouble || bPresent;
		D.PictureOr(Lk.Picture, TEXT("goods"), Pr, !bStands, bStands ? 1.0f : 0.5f);
		// a small mark in its corner: ticked when it stands, red when it stands and does not do its part
		const float Mr = 8.0f, Mx = Pr.R() - 2.0f, My = Pr.B() - 2.0f;
		if (Lk.bTrouble) { D.TroubleMark(Mx, My, Mr); }     // n5-ticket: the shared marks (oxblood "!"; the ink stamp)
		else if (Lk.bDone) { D.DoneMark(Mx, My, Mr); }
		const FName LinkId(*FString::Printf(TEXT("first_link_%d"), i));
		Ctls.Add({ LinkId, Pr, false, true });
		Tip(LinkId, Pr, LinkName(Lk.Id), FString());
		Cx += Ps;
	}
	if (Dd && Nd)
	{
		// the purpose: an arrow, the node's picture, its count under it
		D.IconBold(FName(TEXT("arrow_right")), Cx + Gap, Py + (Ps - As) * 0.5f, As, L.Ink3, 0.5f);
		Cx += As + 2.0f * Gap;
		const FWbRect Pr(Cx + 9.0f, Py, Ps, Ps);
		D.PictureOr(Nd->Picture, TEXT("research"), Pr);
		const FString Ct = FWbDraw::Num(FMath::Min(Dd->Have, Dd->Need)) + TEXT(" / ") + FWbDraw::Num(Dd->Need);
		D.TextBox(Pr.X - 9.0f, Pr.B() + 1.0f, 13.0f, Ct, L.Number(11.5f), L.Ink2, Ps + 18.0f, 0.5f);
		const FName NodeId(TEXT("first_link_node"));
		Ctls.Add({ NodeId, Pr, false, true });
		Tip(NodeId, Pr, WbT(Nd->Name.IsEmpty() ? Nd->Id.ToString() : Nd->Name), FString());
		Cx += Ps + 18.0f;
	}
	// 3b: what the step is for, in at most five words, under the row (the link in hand is lit above it)
	if (!Cap.IsEmpty())
	{
		D.Leader(R.X + Pad, R.R() - Pad, R.B() - CapH - 2.0f);
		D.TextBox(R.X + Pad, R.B() - CapH - 1.0f, CapH, Cap, L.Name(14.0f), L.Ink, R.W - 2.0f * Pad, 0.0f);
	}
	// "go there": the camera to the present step's place
	if (Gd.bGoTo)
	{
		D.Divider(Cx + 6.0f, R.Y + 12.0f, R.H - CapH - 24.0f);
		const FWbRect Br(Cx + 12.0f, R.Y + (R.H - CapH - Bs) * 0.5f, Bs, Bs);
		const FName Id(TEXT("guide_go"));
		const EWbLook S = Hit(Id, Br);
		D.RoundButton(Br, FName(TEXT("eye")), S);
		Tip(Id, Br, TEXT("Go there"), FString());
	}
}

void FWbHud::TroubleMarks()
{
	// a round mark over the engine of a train that cannot do its job (the good it is about, the red "!"); a click: the cure
	if (!Game->GetTrains() || !Game->GetRig() || Game->Chain().IsSandbox()) { return; }
	for (const TPair<uint32, FWbTrainTrouble>& Kv : Game->Chain().Troubles())
	{
		const FWbTrainTrouble& T = Kv.Value;
		if (!T.bShown) { continue; }
		FVector P;
		if (!Game->GetTrains()->EnginePos(T.Train, P)) { continue; }
		FVector2f S;
		if (!Game->GetRig()->Project(P + FVector(0, 0, FWbTune::Get().F(TEXT("first.mark_up_m"), 16.0f) * 100.0f), S)) { continue; }
		S /= Scale;
		if (S.X < -40.0f || S.Y < -40.0f || S.X > W + 40.0f || S.Y > H + 40.0f) { continue; }
		TroubleBadge(T, S.X, S.Y - 18.0f, 36.0f, FName(*FString::Printf(TEXT("cure_%u"), T.Train)));
		// step 3 round 2 (the newcomer's finding 5): wrong wagons: beside the mark, the wrong wagon crossed in red, an
		// arrow, and the right wagon as a ghost ("this train cannot carry logs", not "logs are missing")
		if (T.Kind == EWbTrouble::NothingToCarry && T.CureWagon != 0xFF)
		{
			const FWbChain& Ch = Game->Chain();
			const wbg::TrainInfo Ti = Game->Core().train(T.Train);
			FName Wrong, Right;
			for (const FWbVehicleInfo& V : Ch.Vehicles()) { if (V.Kind == T.CureWagon) { Right = FName(*(TEXT("side_") + V.Picture.ToString())); } }
			for (wbg::VehicleKind K : Ti.vehicles)
			{
				for (const FWbVehicleInfo& V : Ch.Vehicles()) { if (Wrong.IsNone() && V.Kind == uint8(K) && !V.bEngine && V.Good != T.Good) { Wrong = FName(*(TEXT("side_") + V.Picture.ToString())); } }
			}
			const float Ph = 22.0f, Aw = 12.0f;
			const FWbUiPictures& Pics = FWbUiPictures::Get();
			const float Ww = Wrong.IsNone() ? 0.0f : Ph * Pics.Aspect(Wrong), Rw = Right.IsNone() ? 0.0f : Ph * Pics.Aspect(Right);
			if (Rw > 0.0f)
			{
				const float Wd = 8.0f + (Ww > 0.0f ? Ww + 4.0f + Aw + 4.0f : 0.0f) + Rw + 8.0f;
				const FWbRect Cr(S.X + 22.0f, S.Y - 18.0f - (Ph + 8.0f) * 0.5f, Wd, Ph + 8.0f);
				D.Shadow(Cr, FWbShadowLayer{ 0.0f, 1.0f, 3.0f, FWbCol(0.16f, 0.11f, 0.05f, 0.3f) }, 4.0f);
				D.Card(Cr, 4.0f);
				float Px = Cr.X + 8.0f;
				if (Ww > 0.0f)
				{
					const FWbRect Wr(Px, Cr.Y + 4.0f, Ww, Ph);
					D.PictureOr(Wrong, TEXT("goods"), Wr);
					const FWbRect C = Wr.Inset(3.0f);
					D.Lines({ FVector2f(C.X, C.Y), FVector2f(C.R(), C.B()) }, D.L.Neg, 2.5f);
					D.Lines({ FVector2f(C.X, C.B()), FVector2f(C.R(), C.Y) }, D.L.Neg, 2.5f);
					Px += Ww + 4.0f;
					D.IconBold(FName(TEXT("arrow_right")), Px, Cr.Y + (Cr.H - Aw) * 0.5f, Aw, D.L.Ink2, 0.5f);
					Px += Aw + 4.0f;
				}
				const FWbRect Rr(Px, Cr.Y + 4.0f, Rw, Ph);
				D.PictureOr(Right, TEXT("goods"), Rr, false, 0.5f);
				D.Stroke(Rr.Inset(-1.5f), D.L.Accent, 3.0f, 1.5f, false);
				Panes.Add(Cr);
			}
		}
		// a small pointer down to the engine
		D.Lines({ FVector2f(S.X - 4.0f, S.Y), FVector2f(S.X, S.Y + 5.0f), FVector2f(S.X + 4.0f, S.Y) }, D.L.Neg, 2.0f);
	}
}

void FWbHud::TroubleBadge(const FWbTrainTrouble& T, float Cx, float Cy, float Size, FName Id)
{
	const FWbRect R(Cx - Size * 0.5f, Cy - Size * 0.5f, Size, Size);
	const EWbLook S = Hit(Id, R);
	const FName Pic = T.Kind == EWbTrouble::NoRoute ? FName(TEXT("pic_station")) : T.Picture;
	D.RoundPicture(R, Pic, S, false, true, 1.0f, TEXT("warning"));
	Tip(Id, R, TroubleLine(T), FString());
	Panes.Add(R);
}

void FWbHud::GuideGhost()
{
	// the guide's ghost in the world (a sawmill where it fits): the chain's drawing shows it; hidden while the Works
	// tool's own ghost stands on it (they are one and the same then)
	AWbChainDraw* Cd = Game->GetChainDraw();
	if (!Cd) { return; }
	const FWbGuide& Gd = Game->Chain().Guide();
	bool bShow = Gd.bGhost && !Gd.bQuiet && Game->InGame() && !Game->Chain().IsSandbox() && !Game->Chain().Turn().Before(Game->Chain().Turn().B.GuideAt);     // step 3: the turn shows its ghost at 9.0 s
	const FWbTools& T = Game->Tools();
	if (bShow && T.GetTool() == EWbTool::Works && T.bHover && Gd.GhostTiles.Contains(T.HoverTile)) { bShow = false; }
	const uint64 Key = bShow ? (uint64(uint32(Gd.GhostX)) << 40) ^ (uint64(uint32(Gd.GhostY)) << 16) ^ (uint64(Gd.GhostTurn) << 8) ^ uint64(Gd.GhostKind) ^ 1ull : 0ull;
	if (Key == GhostShownKey) { return; }
	GhostShownKey = Key;
	Cd->ShowSuggest(bShow, Gd.GhostKind, Gd.GhostTiles, Gd.GhostTurn);
	// step 3 round 2 (the second tester's moment 8): the trees on the ghost's tiles go while it stands (building clears them)
	if (Game->GetLand() && Game->GetLand()->GetCover()) { Game->GetLand()->GetCover()->SetHidden(bShow ? Gd.GhostTiles : FIntRect(0, 0, 0, 0)); }
}

void FWbHud::StationReachCard(float X, float& Y)
{
	// placing a station: what it would give and take there, as pictures (logs come in at a camp; a sawmill takes logs;
	// a town gives and takes passengers): goods in, an arrow, the station, an arrow, goods taken
	const FWbChain& Ch = Game->Chain();
	TArray<FName> Gives, Takes;
	for (const FWbSite& S : Ch.Sites())
	{
		if (!S.bLit || S.Kind == EWbSiteKind::Station) { continue; }
		if (S.Kind == EWbSiteKind::Source && !S.bDormant) { for (const FWbGoodCount& G : S.Outputs) { if (const FWbGood* Gd = Ch.Good(G.Good)) { Gives.AddUnique(Gd->Picture); } } }
		if (S.Kind == EWbSiteKind::Works && Ch.WorksKinds().IsValidIndex(S.WorksKind)) { for (int32 G : Ch.WorksKinds()[S.WorksKind].Takes) { if (const FWbGood* Gd = Ch.Good(G)) { Takes.AddUnique(Gd->Picture); } } }
	}
	if (Ch.GhostTown() && Ch.IsAge())
	{
		const int32 People = Ch.GoodIndex(TEXT("passengers"));
		if (const FWbGood* Gd = Ch.Good(People)) { Gives.AddUnique(Gd->Picture); Takes.AddUnique(Gd->Picture); }
	}
	const FWbLook& L = D.L;
	const float Ps = 26.0f, As = 12.0f, Pad = 6.0f;
	const bool bNothing = Gives.Num() == 0 && Takes.Num() == 0;
	const int32 N = Gives.Num() + Takes.Num() + 1;
	const float Wd = Pad * 2.0f + N * (Ps + 2.0f) + (Gives.Num() ? As + 6.0f : 0.0f) + (Takes.Num() ? As + 6.0f : 0.0f);
	const FWbRect R(FMath::Min(X, W - Wd - 6.0f), Y, Wd, Ps + 2.0f * Pad - 2.0f);
	const FWbArrive Arrive(D, WbKey(TEXT("station_reach_card")), R, EWbArrive::Fade);
	D.Card(R, 4.0f);
	float Cx = R.X + Pad;
	const float Py = R.Y + (R.H - Ps) * 0.5f;
	for (const FName& G : Gives) { D.PictureOr(G, TEXT("goods"), FWbRect(Cx, Py, Ps, Ps)); Cx += Ps + 2.0f; }
	if (Gives.Num()) { D.IconBold(FName(TEXT("arrow_right")), Cx + 2.0f, R.Y + (R.H - As) * 0.5f, As, L.Ink2, 0.5f); Cx += As + 6.0f; }
	D.PictureOr(TEXT("pic_station"), TEXT("station"), FWbRect(Cx, Py, Ps, Ps), bNothing, bNothing ? 0.5f : 1.0f); Cx += Ps + 2.0f;
	if (Takes.Num()) { D.IconBold(FName(TEXT("arrow_right")), Cx + 2.0f, R.Y + (R.H - As) * 0.5f, As, L.Ink2, 0.5f); Cx += As + 6.0f; }
	for (const FName& G : Takes) { D.PictureOr(G, TEXT("goods"), FWbRect(Cx, Py, Ps, Ps)); Cx += Ps + 2.0f; }
	Y = R.B() + 6.0f;
}

namespace
{
	/** 3b: a small card of goods: each good's picture, "have / need" (the need in the refusal tone while short) and a thin
	 *  bar of how full it is. Engine styling only (the card, the bar); the pictures are the goods' own. */
	FWbRect WbShortCard(FWbDraw& D, const FWbLook& L, float X, float Y, const TArray<TPair<FName, TPair<int64, int64>>>& Items, float Alpha)
	{
		const FWbFont Nf = L.Number(13.0f);
		const float Ps = 24.0f;
		float W = 8.0f;
		TArray<FString> Txt;
		for (const auto& It : Items) { Txt.Add(FWbDraw::Num(It.Value.Key) + TEXT(" / ") + FWbDraw::Num(It.Value.Value)); W += Ps + 4.0f + D.TextW(Txt.Last(), Nf) + 10.0f; }
		const FWbRect R(X, Y, W, Ps + 14.0f);
		D.PushXf(FVector2f(0, 0), 1.0f, FVector2f(0, 0), Alpha);
		for (const FWbShadowLayer& Sh : L.ShadowTight) { D.Shadow(R, Sh, 4.0f); }
		D.Fill(R, L.CardSolid, 4.0f);
		D.Stroke(R, L.Neg.MulA(0.8f), 4.0f, 1.5f, false);
		float Cx = R.X + 8.0f;
		for (int32 i = 0; i < Items.Num(); ++i)
		{
			D.PictureOr(Items[i].Key, TEXT("goods"), FWbRect(Cx, R.Y + 4.0f, Ps, Ps));
			Cx += Ps + 4.0f;
			const float Tw = D.TextW(Txt[i], Nf);
			D.TextBox(Cx, R.Y + 4.0f, Ps, Txt[i], Nf, L.Ink, Tw + 1.0f, 0.0f);
			const float Fr = Items[i].Value.Value > 0 ? FMath::Clamp(float(Items[i].Value.Key) / float(Items[i].Value.Value), 0.0f, 1.0f) : 1.0f;
			const FWbRect Bg(Cx, R.B() - 7.0f, Tw, 3.0f);
			D.Fill(Bg, L.Neg.MulA(0.18f), 1.5f);
			D.Fill(FWbRect(Bg.X, Bg.Y, Bg.W * Fr, Bg.H), L.Neg, 1.5f);
			Cx += Tw + 10.0f;
		}
		D.PopXf();
		return R;
	}
}

void FWbHud::GuidePayChip()
{
	const FWbGuide& Gd = Game->Chain().Guide();
	if (Gd.PayGood < 0 || Gd.PayFor.IsNone()) { return; }
	const FWbGood* G = Game->Chain().Good(Gd.PayGood);
	if (!G) { return; }
	// the wait teaches the stock: the pin on the good's well while it fills
	if (const FWbRect* Wr = StockRects.Find(Gd.PayGood)) { Pin(FVector2f(Wr->X + Wr->W * 0.5f, Wr->B() + 22.0f), 3, 1.0f, true); }     // under the well's count, pointing up
	// 3b : a clone's wait is a row inside its card (FWbPanels::PayRow)
	if (Gd.PayFor == FName(TEXT("train_clone")) || Gd.PayFor == FName(TEXT("depot_clone"))) { return; }
	const float Age = float(FPlatformTime::Seconds() - ShortPopTime);
	const float Bump = ShortGoods.Contains(Gd.PayGood) && Age >= 0.0f && Age < 0.4f ? 1.0f + 0.22f * FMath::Sin(PI * Age / 0.4f) : 1.0f;
	TArray<TPair<FName, TPair<int64, int64>>> Items;
	Items.Add(TPair<FName, TPair<int64, int64>>(G->Picture, TPair<int64, int64>(Gd.PayHave, Gd.PayNeed)));
	for (const FCtl& C : PrevCtls)
	{
		if (C.Id != Gd.PayFor) { continue; }
		if (C.R.H >= 70.0f)
		{
			// a buy tile: a band inside its foot, over the cost chips it already shows
			const FWbLook& L = D.L;
			const FWbFont Nf = L.Number(12.0f);
			const FString Txt = FWbDraw::Num(Gd.PayHave) + TEXT(" / ") + FWbDraw::Num(Gd.PayNeed);
			const FWbRect Band(C.R.X + 3.0f, C.R.B() - 30.0f, C.R.W - 6.0f, 27.0f);
			D.PushXf(FVector2f(0.0f, 0.0f), Bump, FVector2f(Band.X + Band.W * 0.5f, Band.Y + Band.H * 0.5f), 1.0f);
			D.Fill(Band, L.CardSolid, 3.0f);
			D.Stroke(Band, L.Neg.MulA(0.8f), 3.0f, 1.5f, false);
			D.PictureOr(G->Picture, TEXT("goods"), FWbRect(Band.X + 3.0f, Band.Y + 2.0f, 19.0f, 19.0f));
			D.TextBox(Band.X + 25.0f, Band.Y + 2.0f, 19.0f, Txt, Nf, L.Ink, Band.W - 28.0f, 0.0f);
			const float Fr = Gd.PayNeed > 0 ? FMath::Clamp(float(Gd.PayHave) / float(Gd.PayNeed), 0.0f, 1.0f) : 1.0f;
			const FWbRect Bg(Band.X + 4.0f, Band.B() - 5.0f, Band.W - 8.0f, 3.0f);
			D.Fill(Bg, L.Neg.MulA(0.18f), 1.5f);
			D.Fill(FWbRect(Bg.X, Bg.Y, Bg.W * Fr, Bg.H), L.Neg, 1.5f);
			D.PopXf();
			return;
		}
		// a bar button: over it (the bar sits low on the screen), else under the control
		const float Y = C.R.B() + 46.0f > H - 10.0f ? C.R.Y - 44.0f : C.R.B() + 6.0f;
		D.PushXf(FVector2f(0.0f, 0.0f), Bump, FVector2f(C.R.X + C.R.W * 0.5f, Y + 19.0f), 1.0f);
		WbShortCard(D, D.L, FMath::Clamp(C.R.X + C.R.W * 0.5f - 60.0f, 6.0f, W - 180.0f), Y, Items, 1.0f);
		D.PopXf();
		return;
	}
}

void FWbHud::ShortPopDraw()
{
	// 3b : at a refused click the missing good's picture rises from the pointer for a second,
	// its "have / need" under it; the control's own wait (PayRow, the band, the chip) bumps at the same moment
	const float Age = float(FPlatformTime::Seconds() - ShortPopTime);
	const float Life = FWbTune::Get().F(TEXT("guide.short_pop_s"), 1.3f);
	if (Age > Life || Age < 0.0f || ShortPop.Num() == 0) { return; }
	const FWbLook& L = D.L;
	const FVector2f P = ShortPopAt / Scale;
	const float U = Age / Life;
	const float Rise = 46.0f * (1.0f - FMath::Pow(1.0f - FMath::Min(1.0f, Age / 0.6f), 3.0f));
	const float A = FMath::Clamp(Age / 0.08f, 0.0f, 1.0f) * FMath::Clamp((1.0f - U) / 0.3f, 0.0f, 1.0f);
	const float Pop = Age < 0.25f ? 1.0f + 0.3f * FMath::Sin(PI * Age / 0.25f) : 1.0f;
	const FWbFont Nf = L.Number(13.0f);
	float Cx = P.X + 14.0f - (ShortPop.Num() - 1) * 26.0f;
	for (const FShortPop& Sp : ShortPop)
	{
		const FWbGood* G = Game->Chain().Good(Sp.Good);
		if (!G) { continue; }
		const float Ps = 38.0f;
		const FVector2f C(Cx, P.Y - 30.0f - Rise);
		D.PushXf(FVector2f(0.0f, 0.0f), Pop, C, A);
		const FWbRect Disc(C.X - Ps * 0.5f - 5.0f, C.Y - Ps * 0.5f - 5.0f, Ps + 10.0f, Ps + 10.0f);
		for (const FWbShadowLayer& Sh : L.ShadowLift) { D.Shadow(Disc, Sh, Disc.W * 0.5f); }
		D.Fill(Disc, L.CardSolid, Disc.W * 0.5f);
		D.Stroke(Disc, L.Neg, Disc.W * 0.5f, 2.0f, false);
		D.PictureOr(G->Picture, TEXT("goods"), FWbRect(C.X - Ps * 0.5f, C.Y - Ps * 0.5f, Ps, Ps));
		const FString Txt = FWbDraw::Num(FMath::Min(Game->Chain().StockOf(Sp.Good), Sp.Need)) + TEXT(" / ") + FWbDraw::Num(Sp.Need);     // live, as the card's row counts
		const float Tw = D.TextW(Txt, Nf);
		const FWbRect Tag(C.X - Tw * 0.5f - 6.0f, Disc.B() + 2.0f, Tw + 12.0f, 20.0f);
		D.Fill(Tag, L.CardSolid, 3.0f);
		D.TextBox(Tag.X + 6.0f, Tag.Y + 1.0f, 18.0f, Txt, Nf, L.Neg, Tw + 1.0f, 0.0f);
		D.PopXf();
		Cx += 52.0f;
	}
}

void FWbHud::OpenEndMarks()
{
	// step 3 round 2 (the newcomer's finding 2): with the Track tool in hand, every platform's open end carries a small
	// teal chevron pointing out of it (a drag that ends within a tile of it joins it)
	const FWbTools& T = Game->Tools();
	if (T.GetTool() != EWbTool::Track || T.IsRemove() || !Game->GetRig() || !Game->GetLand()) { return; }
	const float B = 0.5f + 0.5f * FMath::Sin(float(FPlatformTime::Seconds()) * 2.0f * PI / 1.4f);
	for (const FWbTools::FOpenEnd& E : T.OpenEnds())
	{
		const double Cx = E.Tile.X + 0.5, Cy = E.Tile.Y + 0.5;
		FVector2f P, Q;
		if (!Game->GetRig()->Project(Wb::ToUE(Cx, Cy, Game->GetLand()->SurfaceLevel(Cx, Cy)), P)) { continue; }
		if (!Game->GetRig()->Project(Wb::ToUE(Cx + E.Dir.X * 0.5, Cy + E.Dir.Y * 0.5, Game->GetLand()->SurfaceLevel(Cx + E.Dir.X * 0.5, Cy + E.Dir.Y * 0.5)), Q)) { continue; }
		P /= Scale; Q /= Scale;
		if (P.X < -20.0f || P.Y < -20.0f || P.X > W + 20.0f || P.Y > H + 20.0f) { continue; }
		FVector2f Dv = Q - P;
		if (Dv.SizeSquared() < 1e-3f) { continue; }
		Dv.Normalize();
		const FVector2f Nv(-Dv.Y, Dv.X);
		const float Sz = 9.0f;
		const FVector2f Tip = P + Dv * (Sz + 3.0f * B);
		D.Lines({ Tip - Dv * Sz + Nv * Sz * 0.8f, Tip, Tip - Dv * Sz - Nv * Sz * 0.8f }, D.L.Accent.WithA(0.9f), 3.0f);
		D.Fill(FWbRect(P.X - 3.5f, P.Y - 3.5f, 7.0f, 7.0f), D.L.Accent.WithA(0.9f), 3.5f);
	}
}

void FWbHud::GuideToolTarget()
{
	// step 3 round 2 (the newcomer's finding 1): the ghost's own tool is in hand and the pointer is elsewhere: the ghost
	// stays marked where it stands (its ring and chevron), the target of the tool; over it the tool's preview becomes it
	const FWbTools& T = Game->Tools();
	// 3b: the ghost stays shown (its tiles outlined, the pin) all the while its tool is in hand, also during a drag: the
	// drag goes over it, piece by piece
	const FWbGuide& Gd = Game->Chain().Guide();
	if (!T.IsCmdGhostTool())
	{
		// s3b-game-c1 (the blind tester: two styles for one kind of step): a station's or a depot's place is shown the one
		// way at every step, its tiles outlined in the pin's colour; with no tool in hand its white ghost stands in it too
		const wbg::CmdKind K = wbg::CmdKind(Gd.CmdKind);
		if (Game->InGame() && !Gd.bQuiet && (K == wbg::CmdKind::BuildStation || K == wbg::CmdKind::BuildDepot) && Gd.CmdTiles.Width() > 0 && Gd.CmdTiles.Width() <= 8 && Gd.CmdTiles.Height() <= 8)
		{
			const float B = 0.5f + 0.5f * FMath::Sin(float(Now) * 2.0f * PI / 1.7f);
			OutlineTiles(Gd.CmdTiles, PinColor().WithA(0.75f + 0.25f * B), 2.6f);
		}
		return;
	}
	const FIntRect& R = Gd.CmdTiles;
	const double Cx = (R.Min.X + R.Max.X) * 0.5, Cy = (R.Min.Y + R.Max.Y) * 0.5;
	GuideMarkOne(Wb::ToUE(Cx, Cy, Game->GetLand() ? Game->GetLand()->SurfaceLevel(Cx, Cy) : 0.0), R, 3);
}

void FWbHud::GuideHintLine()
{
	// n5-first round 2: no line could be suggested between the camp's station and the sawmill's: a dotted line on the
	// land between their nearest ends (it builds nothing; the track tool lays it)
	const FWbGuide& Gd = Game->Chain().Guide();
	if (!Gd.bHintLine || Gd.bQuiet || !Game->GetRig() || !Game->GetLand()) { return; }
	// step 3 round 2 (the newcomer's finding 2): along the way's own runs and curves when one fits (one click on it builds
	// them: under the pointer the dots grow and brighten); else the straight line between the two ends, as before
	const bool bOn = Game->Tools().OnHintLine();
	const float Phase = float(FMath::Fmod(Now * 1.2, 1.0));
	TArray<TPair<FVector2D, FVector2D>> Segs;
	for (const FWbGuideCmd& G : Gd.HintCmds) { Segs.Add({ FVector2D(G.X + 0.5, G.Y + 0.5), FVector2D(G.X1 + 0.5, G.Y1 + 0.5) }); }
	if (Segs.Num() == 0) { Segs.Add({ Gd.HintA, Gd.HintB }); }
	for (const TPair<FVector2D, FVector2D>& Sg : Segs)
	{
		const double Len = FVector2D::Distance(Sg.Key, Sg.Value);
		const int32 N = FMath::Clamp(FMath::RoundToInt(Len * 2.0), 1, 400);
		for (int32 i = 0; i < N; ++i)
		{
			const double T = (double(i) + Phase) / double(N);
			const FVector2D M = FMath::Lerp(Sg.Key, Sg.Value, T);
			FVector2f S;
			if (!Game->GetRig()->Project(Wb::ToUE(M.X, M.Y, Game->GetLand()->SurfaceLevel(M.X, M.Y)), S)) { continue; }
			S /= Scale;
			D.NewDot(S.X, S.Y, bOn ? 5.5f : 3.5f);     // the shared teal dot with its ivory ring (ticket's look)
		}
	}
}

void FWbHud::GuideCaption()
{
	// 3b: the age's leads (no chain row): the caption as a slip on the goal card's top edge
	const FWbGuide& Gd = Game->Chain().Guide();
	if (Gd.bFirst || Gd.Step.IsNone() || Gd.bQuiet || GoalRect.W <= 0.0f || Game->Chain().IsSandbox()) { return; }
	const FString Cap = WbCaptionFor(Gd, Game->Chain(), Game->Core().works_map());
	if (Cap.IsEmpty()) { return; }
	const FWbLook& L = D.L;
	const FWbFont F = L.Name(14.0f);
	const float Tw = D.TextW(Cap, F) + 24.0f;
	const FWbRect R(GoalRect.X, GoalRect.Y - 32.0f, Tw, 28.0f);
	D.Card(R, 4.0f);
	D.Fill(FWbRect(R.X + 8.0f, R.Y + 11.0f, 6.0f, 6.0f), L.Accent, 3.0f);
	D.TextBox(R.X + 18.0f, R.Y, R.H, Cap, F, L.Ink);
}
