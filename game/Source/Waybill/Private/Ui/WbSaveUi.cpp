// Step 2b (ui-age): the screen of saves and the quiet save mark. See Ui/WbSaveUi.h.
// Every save is a card: the picture of the map at that time with the largest town's name on it, under it the age (its
// numeral on a small plate), the time played (a clock and h:mm) and when it was saved (day-month and the time, numbers
// only), and a line of what the company had: the stock's three goods and its trains. The game's own saves carry a
// small turning-arrows badge; the latest save a teal dot. To load: every save, newest first, a click on a card. To
// save by hand: the five slots, an empty one a plus; a slot that holds a save asks once before it is written over.
// The bin in a card's corner asks once before it deletes: the card itself turns to the question (the bin or the disc,
// a tick and a cross). No sentence anywhere.
#include "Ui/WbSaveUi.h"
#include "Ui/WbPanels.h"
#include "Ui/WbUiLang.h"
#include "WbChain.h"
#include "WbGame.h"
#include "WbCommon.h"
#include "Misc/Paths.h"
#include "Engine/Texture2D.h"
#include "InputCoreTypes.h"

namespace
{
	const float CardW = 304.0f, PicH = 171.0f, InfoH = 44.0f, StockH = 34.0f, CardH = PicH + InfoH + StockH, Gap = 18.0f, Pad = 28.0f, HeadH = 76.0f;
	const TCHAR* Roman[] = { TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V"), TEXT("VI") };

	bool GOpen = false, GSaving = false;
	int32 GAsk = -1;            // the slot a question is asked about (-1 none)
	bool GAskDelete = false;    // the question: delete it (else: write over it)
	float GScroll = 0.0f;
	double GOpenedAt = 0.0;
	double GSavedAt = -1e9;     // a save by hand just made on this screen: the tick on its card
	int32 GSavedSlot = -1;
	int32 GStandIn = 0;         // scripts only (action saves_standin_<n>): n made-up saves, to judge the screen without files

	FString Played(double Seconds)
	{
		const int32 M = FMath::Max(0, int32(Seconds / 60.0));
		return FString::Printf(TEXT("%d:%02d"), M / 60, M % 60);
	}
}

bool FWbSaveUi::IsOpen() { return GOpen; }
int32 FWbSaveUi::Asking(bool* bDelete) { if (bDelete) { *bDelete = GAskDelete; } return GOpen ? GAsk : -1; }

void FWbSaveUi::Open(bool bSaving)
{
	GOpen = true;
	GSaving = bSaving;
	GAsk = -1;
	GScroll = 0.0f;
	GOpenedAt = FPlatformTime::Seconds();
}

void FWbSaveUi::Close(UWbGame* Game)
{
	GOpen = false;
	GAsk = -1;
	if (Game) { WbAge::SaveScreenClosed(Game); }
}

void FWbSaveUi::Wheel(float Delta) { GScroll -= Delta * 90.0f; }

bool FWbSaveUi::Action(UWbGame* Game, const FString& S)
{
	if (S.StartsWith(TEXT("saves_standin_"))) { GStandIn = FCString::Atoi(*S.RightChop(14)); return true; }
	// by hand, from play only (the title has nothing to save)
	if (S == TEXT("saves_save")) { if (Game->InGame()) { if (GOpen && GSaving) { Close(Game); } else { Open(true); } } return true; }
	if (S == TEXT("menu_load") || S == TEXT("saves_load")) { if (GOpen && !GSaving) { Close(Game); } else { Open(false); } return true; }
	if (!GOpen) { return false; }
	if (S == TEXT("saves_close")) { Close(Game); return true; }
	if (S == TEXT("saves_no")) { GAsk = -1; return true; }
	if (S == TEXT("saves_yes"))
	{
		if (GAsk >= 0)
		{
			if (GAskDelete) { WbAge::SaveDelete(Game, GAsk); }
			else { WbAge::SaveInto(Game, GAsk); GSavedAt = FPlatformTime::Seconds(); GSavedSlot = GAsk; }
		}
		GAsk = -1;
		return true;
	}
	if (S.StartsWith(TEXT("saves_ask_delete_"))) { GAsk = FCString::Atoi(*S.RightChop(17)); GAskDelete = true; return true; }
	if (S == TEXT("saves_ready_gate")) { Close(Game); Game->Action(TEXT("load_ready_gate")); return true; }     // step 3 round 2 (item 11)
	if (S == TEXT("saves_ready_late")) { Close(Game); Game->Action(TEXT("load_ready_late")); return true; }
	if (S == TEXT("saves_ready_age3_turn")) { Close(Game); Game->Action(TEXT("load_ready_age3_turn")); return true; }     // step 4a
	if (S == TEXT("saves_ready_age3_town")) { Close(Game); Game->Action(TEXT("load_ready_age3_town")); return true; }
	if (S.StartsWith(TEXT("saves_pick_")))
	{
		const int32 Slot = FCString::Atoi(*S.RightChop(11));
		if (!GSaving) { Close(Game); WbAge::SaveLoad(Game, Slot); return true; }
		// an empty slot is saved into at once; a slot that holds a save asks once before it is written over
		bool bUsed = false;
		for (const FWbAgeSave& Sv : WbAge::Saves(Game)) { if (Sv.Slot == Slot) { bUsed = Sv.bUsed; } }
		if (bUsed) { GAsk = Slot; GAskDelete = false; }
		else { WbAge::SaveInto(Game, Slot); GSavedAt = FPlatformTime::Seconds(); GSavedSlot = Slot; }
		return true;
	}
	return false;
}

bool FWbSaveUi::Key(UWbGame* Game, const FKey& K, bool bCtrl, bool bShift)
{
	if (bCtrl && bShift && K == EKeys::S) { Action(Game, TEXT("saves_save")); return true; }
	if (!GOpen) { return false; }
	if (K == EKeys::Escape) { if (GAsk >= 0) { GAsk = -1; } else { Close(Game); } return true; }
	if (K == EKeys::Enter && GAsk >= 0) { Action(Game, TEXT("saves_yes")); return true; }
	return true;     // nothing under the screen takes a key
}

void FWbPanels::SaveScreen()
{
	// once a frame, whoever calls first (the HUD's Paint over the title and the game; the dock in play until then)
	static uint64 DrawnFrame = ~0ull;
	if (DrawnFrame == GFrameCounter) { return; }
	DrawnFrame = GFrameCounter;
	const double NowS = FPlatformTime::Seconds();
	// game-age's own flag (its save_open action) opens this screen too: to save in play, to load on the title
	if (!GOpen && WbAge::SaveScreenAsked(Game)) { FWbSaveUi::Open(Game->InGame() && Game->GetScreen() == EWbScreen::None); }
	// ---- the quiet mark: the game saved itself, or Ctrl+S saved (in play, bottom right; never over the screen) ----
	double Since = 0.0;
	bool bAuto = false;
	if (!GOpen && Game->GetScreen() == EWbScreen::None && WbAge::Saved(Game, Since, bAuto))
	{
		// in at once, the disc for a moment, then a tick, out: under three seconds in all. Saved by hand: teal from
		// the start (it answers the key); by the game: quiet ink
		const float In = FMath::Clamp(float(Since / 0.18), 0.0f, 1.0f), Out = FMath::Clamp(float((2.6 - Since) / 0.5), 0.0f, 1.0f);
		const float A = FMath::Min(In, Out);
		if (A > 0.01f)
		{
			const float Sz = bAuto ? 32.0f : 38.0f;
			const FWbRect R(H.W - D.L.Margin - Sz, H.H - D.L.BarBottom - Sz, Sz, Sz);
			D.PushXf(FVector2f(0.0f, (1.0f - In) * (1.0f - In) * 10.0f), 1.0f, FVector2f(R.X + Sz * 0.5f, R.Y + Sz * 0.5f), A * (bAuto ? 0.85f : 1.0f));
			for (const FWbShadowLayer& L : D.L.ShadowTight) { D.Shadow(R, L, Sz * 0.5f); }
			D.Fill(R, D.L.CardSolid, Sz * 0.5f);
			D.Stroke(R, bAuto ? D.L.Edge : D.L.Accent, Sz * 0.5f, bAuto ? 1.0f : 1.5f, bAuto);
			const bool bDone = Since > 0.9;
			if (bDone && GWbTicket) { D.Stamp(R.X + Sz * 0.5f, R.Y + Sz * 0.5f, Sz * 0.66f); }     // ticket: saved, stamped
			else { BoldIcon(bDone ? FName(TEXT("check")) : FName(TEXT("save")), R.X + Sz * 0.25f, R.Y + Sz * 0.25f, Sz * 0.5f, bDone || !bAuto ? D.L.Accent : D.L.Ink2); }
			D.PopXf();
		}
	}
	if (!GOpen) { return; }

	// ---- the screen ----
	const FWbChain& Chn = Game->Chain();
	TArray<FWbAgeSave> All = WbAge::Saves(Game);
	if (GStandIn > 0)
	{
		All.Reset();
		for (int32 i = 0; i < 8; ++i)
		{
			FWbAgeSave Sv;
			Sv.Slot = i; Sv.bAuto = i < 3; Sv.bUsed = i < GStandIn; Sv.Age = i == 5 ? 1 : 0; Sv.PlayedSeconds = 600.0 + 4300.0 * (8 - i); Sv.bLatest = i == 0;
			Sv.When = FDateTime::Now() - FTimespan::FromMinutes(7.0 + 190.0 * i);
			Sv.Name = i % 2 ? TEXT("Bramcombe") : TEXT("Yarby");
			Sv.Trains = 2 + i; Sv.Stock[0] = 240 + 310 * i; Sv.Stock[1] = 85 * i; Sv.Stock[2] = i > 3 ? 40 * i : 0;
			All.Add(Sv);
		}
	}
	// saving by hand: the slots made by hand, in their order (an empty one is a plus); loading: every save, newest first
	TArray<FWbAgeSave> Rows;
	for (const FWbAgeSave& Sv : All) { if (GSaving ? !Sv.bAuto : Sv.bUsed) { Rows.Add(Sv); } }
	if (!GSaving) { Rows.Sort([](const FWbAgeSave& A, const FWbAgeSave& B) { return A.When > B.When; }); }
	// step 3 round 2 : loading, first of all: the game shipped with the build, "The first age,
	// at its gate" (a card of its own: the age's ticket art, a ticket badge, no date, no bin; never the player's)
	const int32 ReadySlot = -100, ReadyLate = -101, Ready3Turn = -102, Ready3Town = -103;
	if (!GSaving)
	{
		FWbAgeSave Rd; Rd.Slot = ReadySlot; Rd.bUsed = true; Rd.Name = WbT(TEXT("The first age, at its gate")); Rows.Insert(Rd, 0);
		if (FPaths::FileExists(Wb::DataDir() / TEXT("save_s3b_age2_engines.hex"))) { FWbAgeSave Rl; Rl.Slot = ReadyLate; Rl.bUsed = true; Rl.Name = WbT(TEXT("The second age, its engines")); Rows.Insert(Rl, 1); }
		// step 4a (section 14): the third age's two at the head of the load screen
		if (FWbChain::HasReady3(4)) { FWbAgeSave R3; R3.Slot = Ready3Town; R3.bUsed = true; R3.Name = WbT(TEXT("The third age")); Rows.Insert(R3, 0); }
		if (FWbChain::HasReady3(3)) { FWbAgeSave R3; R3.Slot = Ready3Turn; R3.bUsed = true; R3.Name = WbT(TEXT("The third age begins")); Rows.Insert(R3, 0); }
	}
	const int32 N = Rows.Num();
	const FWbRect Screen(0.0f, 0.0f, H.W, H.H);
	const float Arrive = Ease(TEXT("saves_screen"), GSaving ? 1 : 0, 0.0f, 1.0f, 40.0f);
	D.Fill(Screen, D.L.Scrim.MulA(1.35f * Arrive));
	H.Panes.Add(Screen);
	const int32 MaxCols = FMath::Max(3, FMath::Min(5, int32((H.W - 2 * 80.0f - 2 * Pad + Gap) / (CardW + Gap))));
	const int32 Cols = FMath::Clamp(N <= MaxCols ? N : (N + 1) / 2, 3, MaxCols);
	const int32 NRows = FMath::Max(1, (N + Cols - 1) / Cols);
	const float GridW = Cols * CardW + (Cols - 1) * Gap, GridH = NRows * CardH + (NRows - 1) * Gap;
	const float MaxH = H.H - 2 * 70.0f;
	const float Cw = GridW + 2 * Pad, Chh = FMath::Min(MaxH, HeadH + GridH + Pad);
	const FWbRect Cr((H.W - Cw) * 0.5f, FMath::RoundToFloat((H.H - Chh) * 0.46f), Cw, Chh);
	ArriveBegin(TEXT("saves_card"), GSaving ? 1 : 0, 0, Cr, 1);
	D.Card(Cr, -1.0f, true);
	if (GWbTicket) { D.Leader(Cr.X + Pad, Cr.R() - Pad, Cr.Y + HeadH - 10.0f); }     // ticket: the head ends in a dotted rule
	else
	{
		D.Fill(Cr.Inset(1.0f), D.L.CardSolid, D.L.Radius - 1.0f);
		D.FillR(FWbRect(Cr.X + 1.0f, Cr.Y + HeadH - 10.0f, Cr.W - 2.0f, Cr.H - HeadH + 9.0f), D.L.WellPress.MulA(0.55f), FVector4f(0.0f, 0.0f, D.L.Radius - 1.0f, D.L.Radius - 1.0f));
	}
	// the head: what this screen does as its symbol on a teal disc (the disc: save; the play triangle: load), the
	// time played in this game while saving, the close button
	{
		const FWbRect Hd(Cr.X + Pad, Cr.Y + 15.0f, 44.0f, 44.0f);
		D.Fill(Hd, D.L.Accent, 22.0f);
		BoldIcon(GSaving ? FName(TEXT("save")) : FName(TEXT("play")), Hd.X + 11.0f, Hd.Y + 11.0f, 22.0f, FWbCol(1, 1, 1, 1));
		Tip(TEXT("saves_head"), Hd, GSaving ? TEXT("Save") : TEXT("Load"), GSaving ? TEXT("Ctrl+Shift+S") : FString());
		if (GSaving)
		{
			BoldIcon(TEXT("time"), Hd.R() + 16.0f, Hd.Y + 12.0f, 20.0f, D.L.Ink2);
			D.TextBox(Hd.R() + 42.0f, Hd.Y, Hd.H, Played(Chn.HoursPlayed() * 3600.0), D.L.Number(20.0f), D.L.Ink);
		}
		Round(FName(TEXT("saves_close")), Cr.R() - 26.0f, Cr.Y + 26.0f, 14.0f, TEXT("close"), false, true, TEXT("Close"), TEXT("Esc"));
	}
	const float ViewH = Cr.H - HeadH - Pad * 0.5f;
	GScroll = FMath::Clamp(GScroll, 0.0f, FMath::Max(0.0f, GridH - ViewH + 8.0f));
	const float Ox = Cr.X + Pad + (GridW - (FMath::Min(N, Cols) * CardW + (FMath::Min(N, Cols) - 1) * Gap)) * 0.5f * (N < Cols ? 1.0f : 0.0f), Oy = Cr.Y + HeadH - GScroll;
	// the stock's goods as the strip shows them (their pictures for a card's line)
	TArray<FName> StockPics;
	for (const FWbStockChip& Sc : Chn.Stock()) { if (!Sc.bLocked) { StockPics.Add(Sc.Picture); } }
	const FName Fallback[3] = { TEXT("good_timber"), TEXT("good_coal"), TEXT("good_iron") };
	D.PushClip(FWbRect(Cr.X + 2.0f, Cr.Y + HeadH - 9.0f, Cr.W - 4.0f, Cr.H - HeadH + 7.0f));
	for (int32 i = 0; i < N; ++i)
	{
		const FWbRect R(Ox + (i % Cols) * (CardW + Gap), Oy + (i / Cols) * (CardH + Gap), CardW, CardH);
		if (R.B() < Cr.Y + HeadH - 10.0f || R.Y > Cr.B()) { continue; }
		const float Rad = GWbTicket ? 0.0f : D.L.Radius;     // ticket: square pictures inside a notched card
		const FWbAgeSave& Sv = Rows[i];
		if (Sv.Slot == ReadySlot || Sv.Slot == ReadyLate || Sv.Slot == Ready3Turn || Sv.Slot == Ready3Town)
		{
			const bool bLate = Sv.Slot == ReadyLate || Sv.Slot == Ready3Town;     // a game well into its age (its engines below)
			const bool b3 = Sv.Slot == Ready3Turn || Sv.Slot == Ready3Town;     // step 4a
			const FName Rid(Sv.Slot == Ready3Turn ? TEXT("saves_ready_age3_turn") : Sv.Slot == Ready3Town ? TEXT("saves_ready_age3_town") : bLate ? TEXT("saves_ready_late") : TEXT("saves_ready_gate"));
			const EWbLook Rs = H.Hit(Rid, R, false, false);
			const bool bRh = Rs == EWbLook::Hover || Rs == EWbLook::Pressed;
			CtlBegin(R);
			for (const FWbShadowLayer& L : bRh ? D.L.ShadowLift : D.L.Shadow) { D.Shadow(R, L, Rad); }
			if (GWbTicket) { D.Ticket(R, bRh ? D.L.WellHover : D.L.CardSolid, D.L.Notch, D.L.Edge, 0); D.Paper(R.Inset(1.0f)); }
			else { D.Fill(R, bRh ? D.L.WellHover : D.L.CardSolid, Rad); }
			const FWbRect Pr = GWbTicket ? FWbRect(R.X + 5.0f, R.Y + 5.0f, R.W - 10.0f, PicH - 5.0f) : FWbRect(R.X, R.Y, R.W, PicH);
			D.FillR(Pr, D.L.WellPress, FVector4f(Rad, Rad, 0.0f, 0.0f));
			// the second age's ticket (the turn this game is for), at its own aspect inside the picture
			{
				const FName Art(b3 ? (bLate ? TEXT("pic_veh_swift") : TEXT("age_ticket_3")) : bLate ? TEXT("pic_veh_express_engine") : TEXT("age_ticket_2"));
				const float Asp = FMath::Max(0.2f, FWbUiPictures::Get().Aspect(Art));
				float Ph = Pr.H - 16.0f, Pw = Ph * Asp;
				if (Pw > Pr.W - 16.0f) { Pw = Pr.W - 16.0f; Ph = Pw / Asp; }
				D.PictureOr(FWbUiPictures::Get().Has(Art) ? Art : FName(TEXT("pic_two_towns")), TEXT("diagram"), FWbRect(Pr.X + (Pr.W - Pw) * 0.5f, Pr.Y + (Pr.H - Ph) * 0.5f, Pw, Ph));
			}
			D.Stroke(GWbTicket ? R.Inset(-1.0f) : R, D.L.Accent, Rad, bRh ? 2.0f : 1.5f, false);
			// a badge: the game's own, shipped (a flag), not a save of the player's
			{
				const FWbRect Bd(R.X + 10.0f, R.Y + 10.0f, 26.0f, 26.0f);
				D.Fill(Bd, D.L.Accent, 13.0f);
				BoldIcon(TEXT("flag"), Bd.X + 5.0f, Bd.Y + 5.0f, 16.0f, FWbCol(1, 1, 1, 1));
			}
			// under it: the age's plate (I, its gate: II follows), the name, the fast-forward mark (Fast brings the turn)
			{
				const float By = Pr.B() + 1.0f, Bh = InfoH + StockH - 1.0f;
				const FWbRect Ap(R.X + 12.0f, By + (InfoH - 28.0f) * 0.5f, 40.0f, 28.0f);
				D.Fill(Ap, D.L.AccentWash, GWbTicket ? 0.0f : 14.0f);
				D.Stroke(Ap, D.L.Accent, GWbTicket ? 0.0f : 14.0f, 1.5f, false);
				D.TextBox(Ap.X, Ap.Y, Ap.H, b3 ? (bLate ? TEXT("III") : TEXT("II")) : bLate ? TEXT("II") : TEXT("I"), D.L.Number(15.0f), D.L.Accent, Ap.W, 0.5f);
				D.TextBox(Ap.R() + 12.0f, By, InfoH, Sv.Name, D.L.Name(14.0f), D.L.Ink);
				D.Leader(R.X + 12.0f, R.R() - 12.0f, Pr.B() + InfoH);
				if (!bLate)
				{
					BoldIcon(TEXT("fast"), R.X + 14.0f, Pr.B() + InfoH + (StockH - 18.0f) * 0.5f, 18.0f, D.L.Accent);
					D.IconBold(FName(TEXT("arrow_right")), R.X + 40.0f, Pr.B() + InfoH + (StockH - 12.0f) * 0.5f, 12.0f, D.L.Ink2, 0.5f);
					D.TextBox(R.X + 58.0f, Pr.B() + InfoH, StockH, b3 ? TEXT("III") : TEXT("II"), D.L.Number(15.0f), D.L.Accent);
				}
				else if (b3)
				{
					// step 4a: the diesels it has running: the Wagtail and the Swift, side pictures
					Pic(TEXT("side_veh_wagtail"), FWbRect(R.X + 12.0f, Pr.B() + InfoH + 6.0f, 70.0f, StockH - 12.0f), 1.0f, true);
					Pic(TEXT("side_veh_swift"), FWbRect(R.X + 90.0f, Pr.B() + InfoH + 6.0f, 70.0f, StockH - 12.0f), 1.0f, true);
				}
				else
				{
					// the engines it has running: the express and the heavy goods engine, side pictures
					Pic(TEXT("side_veh_express_engine"), FWbRect(R.X + 12.0f, Pr.B() + InfoH + 6.0f, 70.0f, StockH - 12.0f), 1.0f, true);
					Pic(TEXT("side_veh_heavy_engine"), FWbRect(R.X + 90.0f, Pr.B() + InfoH + 6.0f, 70.0f, StockH - 12.0f), 1.0f, true);
				}
				(void)Bh;
			}
			if (bRh)
			{
				const FWbRect Pd(Pr.X + Pr.W * 0.5f - 26.0f, Pr.Y + Pr.H * 0.5f - 26.0f, 52.0f, 52.0f);
				D.Fill(Pd, D.L.Accent.MulA(0.92f), 26.0f);
				BoldIcon(TEXT("play"), Pd.X + 14.0f, Pd.Y + 14.0f, 24.0f, FWbCol(1, 1, 1, 1));
			}
			CtlEnd();
			Tip(Rid, R, Sv.Name, FString());
			continue;
		}
		const FName Id(*FString::Printf(TEXT("saves_pick_%d"), Sv.Slot));
		if (!Sv.bUsed)
		{
			// an empty slot: a plus on a quiet card (what is saved is the game as it stands)
			const EWbLook S = H.Hit(Id, R, false, false);
			const bool bHov = S == EWbLook::Hover || S == EWbLook::Pressed;
			CtlBegin(R);
			for (const FWbShadowLayer& L : bHov ? D.L.ShadowLift : D.L.Shadow) { D.Shadow(R, L, Rad); }
			if (GWbTicket) { D.Ticket(R, bHov ? D.L.WellHover : D.L.Card, D.L.Notch, D.L.Edge, 1, 1.0f, 3.0f, 0.3f); D.Paper(R.Inset(1.0f)); if (bHov) { D.Stroke(R.Inset(-1.0f), D.L.Accent, 0.0f, 2.0f, false); } }
			else
			{
				D.Fill(R, bHov ? D.L.WellHover : D.L.Card, Rad);
				D.Stroke(R, bHov ? D.L.Accent : D.L.Edge, Rad, bHov ? 2.0f : 1.0f, !bHov);
			}
			const FWbRect Pd(R.X + R.W * 0.5f - 34.0f, R.Y + R.H * 0.5f - 34.0f, 68.0f, 68.0f);
			D.Fill(Pd, bHov ? D.L.Accent : D.L.AccentWash, 34.0f);
			BoldIcon(TEXT("plus"), Pd.X + 18.0f, Pd.Y + 18.0f, 32.0f, bHov ? FWbCol(1, 1, 1, 1) : D.L.Accent);
			CtlEnd();
			Tip(Id, R, TEXT("Save here"), FString());
			continue;
		}
		const bool bAsk = GAsk == Sv.Slot;
		const bool bCan = GSaving || Sv.bLoadable;
		const EWbLook S = bAsk || !bCan ? EWbLook::Normal : H.Hit(Id, R, false, false);
		const bool bHov = !bAsk && (S == EWbLook::Hover || S == EWbLook::Pressed);
		CtlBegin(R);
		for (const FWbShadowLayer& L : bHov || bAsk ? D.L.ShadowLift : D.L.Shadow) { D.Shadow(R, L, Rad); }
		if (GWbTicket) { D.Ticket(R, bHov ? D.L.WellHover : D.L.CardSolid, D.L.Notch, D.L.Edge, 0); D.Paper(R.Inset(1.0f)); }     // ticket: a card ticket
		else { D.Fill(R, bHov ? D.L.WellHover : D.L.CardSolid, Rad); }
		// the picture of the map at that time (cover-fit); none: two towns on a pale well. ticket: printed on the card,
		// a little inside its edge
		const FWbRect Pr = GWbTicket ? FWbRect(R.X + 5.0f, R.Y + 5.0f, R.W - 10.0f, PicH - 5.0f) : FWbRect(R.X, R.Y, R.W, PicH);
		if (UTexture2D* Tex = Sv.Tex)
		{
			const float Pa = float(Tex->GetSizeX()) / FMath::Max(1, Tex->GetSizeY()), Sa = Pr.W / Pr.H;
			FBox2f Uv(FVector2f(0, 0), FVector2f(1, 1));
			if (Sa > Pa) { const float V = Pa / Sa; Uv = FBox2f(FVector2f(0, 0.5f - V * 0.5f), FVector2f(1, 0.5f + V * 0.5f)); }
			else { const float U = Sa / Pa; Uv = FBox2f(FVector2f(0.5f - U * 0.5f, 0), FVector2f(0.5f + U * 0.5f, 1)); }
			D.Image(Tex, Pr, FWbCol(1, 1, 1, bCan ? 1.0f : 0.45f), Uv, FVector4f(Rad, Rad, 0.0f, 0.0f), true);
		}
		else
		{
			D.FillR(Pr, D.L.WellPress, FVector4f(Rad, Rad, 0.0f, 0.0f));
			Pic(TEXT("pic_two_towns"), FWbRect(Pr.X + Pr.W * 0.5f - 62.0f, Pr.Y + Pr.H * 0.5f - 62.0f, 124.0f, 124.0f), 0.85f);
		}
		// the largest town's name on the picture, light on a soft shade (a name, as on the map)
		if (!Sv.Name.IsEmpty())
		{
			const FWbFont Nf = FWbFont::W(600, 13.5f, 0.04f);
			const float Nw = D.TextW(Sv.Name, Nf);
			const FWbRect Nr(Pr.X + 8.0f, Pr.B() - 28.0f, Nw + 16.0f, 21.0f);
			D.Fill(Nr, FWbCol(0.08f, 0.06f, 0.04f, 0.46f), GWbTicket ? 0.0f : 10.5f);
			D.TextBox(Nr.X + 8.0f, Nr.Y, Nr.H, Sv.Name, Nf, FWbCol::Hex(0xFBF7EE, 0.98f));
		}
		if (GWbTicket)
		{
			D.Stroke(Pr, D.L.Edge.MulA(1.3f), 0.0f);     // the picture's own hair edge
			if (bHov) { D.Stroke(R.Inset(-1.0f), D.L.Accent, 0.0f, 2.0f, false); }
		}
		else
		{
			D.Fill(FWbRect(R.X, Pr.B(), R.W, 1.0f), D.L.Edge);
			D.Stroke(R, bHov ? D.L.Accent : D.L.Edge, Rad, bHov ? 2.0f : 1.0f, !bHov);
		}
		// on the picture: the game's own save (turning arrows) top left; the latest a teal dot beside it; a save from a
		// newer build cannot be loaded: a padlock
		{
			float Bx = R.X + 10.0f;
			if (Sv.bAuto)
			{
				const FWbRect Bd(Bx, R.Y + 10.0f, 26.0f, 26.0f);
				D.Fill(Bd, D.L.CardSolid.WithA(0.92f), 13.0f);
				BoldIcon(TEXT("rotate"), Bd.X + 5.0f, Bd.Y + 5.0f, 16.0f, D.L.Ink2);
				Tip(FName(*FString::Printf(TEXT("saves_auto_%d"), Sv.Slot)), Bd, TEXT("Saved by the game"), FString());
				Bx += 32.0f;
			}
			if (Sv.bLatest) { D.NewDot(Bx + 8.0f, R.Y + 23.0f, 7.0f); }
			if (!bCan) { D.Padlock(Pr.X + Pr.W * 0.5f, Pr.Y + Pr.H * 0.5f, 34.0f); }
		}
		// under it: the age on a small plate, the time played, when
		{
			const float By = Pr.B() + 1.0f, Bh = InfoH - 1.0f;
			const int32 Age = FMath::Clamp(Sv.Age, 0, 5);
			const FWbRect Ap(R.X + 12.0f, By + (Bh - 28.0f) * 0.5f, 40.0f, 28.0f);
			D.Fill(Ap, D.L.AccentWash, GWbTicket ? 0.0f : 14.0f);     // ticket: a stamped box
			D.Stroke(Ap, D.L.Accent, GWbTicket ? 0.0f : 14.0f, 1.5f, false);
			D.TextBox(Ap.X, Ap.Y, Ap.H, Roman[Age], D.L.Number(15.0f), D.L.Accent, Ap.W, 0.5f);
			Tip(FName(*FString::Printf(TEXT("saves_age_%d"), Sv.Slot)), Ap, FString::Printf(TEXT("Age %s"), Roman[Age]), FString());
			const FWbFont Nf = D.L.Number(14.5f);
			const float Tx = Ap.R() + 14.0f;
			BoldIcon(TEXT("time"), Tx, By + (Bh - 17.0f) * 0.5f, 17.0f, D.L.Ink2);
			const float Pw = D.TextBox(Tx + 22.0f, By, Bh, Played(Sv.PlayedSeconds), Nf, D.L.Ink);
			Tip(FName(*FString::Printf(TEXT("saves_played_%d"), Sv.Slot)), FWbRect(Tx, By + 8.0f, Pw + 24.0f, Bh - 16.0f), TEXT("Time played"), FString());
			// when: the day and month, then the time, numbers only
			const FString Day = FString::Printf(TEXT("%d-%d"), Sv.When.GetDay(), Sv.When.GetMonth()), Hm = FString::Printf(TEXT("%d:%02d"), Sv.When.GetHour(), Sv.When.GetMinute());
			const float Hw = D.TextW(Hm, Nf);
			D.TextBox(R.R() - 12.0f - Hw, By, Bh, Hm, Nf, D.L.Ink);
			D.TextBox(R.R() - 12.0f - Hw - 8.0f - 60.0f, By, Bh, Day, D.L.Number(13.0f), D.L.Ink2, 60.0f, 1.0f);
		}
		// what the company had: the stock's goods as small chips, and its trains
		{
			const float Sy = Pr.B() + InfoH;
			D.Leader(R.X + 12.0f, R.R() - 12.0f, Sy);
			float Cx = R.X + 10.0f;
			for (int32 k = 0; k < 3; ++k)
			{
				const FName Gp = StockPics.IsValidIndex(k) ? StockPics[k] : Fallback[k];
				if (k > 0 && Sv.Stock[k] <= 0 && !StockPics.IsValidIndex(k)) { continue; }     // a good not in play then and now
				Cx += Chip(Cx, Sy + 5.0f, 24.0f, Gp, FWbDraw::Num(Sv.Stock[k])) + 2.0f;
			}
			const FString Tn = FString::FromInt(Sv.Trains);
			const float Tw = D.TextW(Tn, D.L.Number(13.0f));
			Pic(TEXT("side_veh_tank_engine"), FWbRect(R.R() - 12.0f - Tw - 6.0f - 34.0f, Sy + 8.0f, 34.0f, 19.0f));
			D.TextBox(R.R() - 12.0f - Tw, Sy + 1.0f, StockH - 1.0f, Tn, D.L.Number(13.0f), D.L.Ink);
		}
		// just saved into: a teal tick over the picture for a moment
		if (GSaving && Sv.Slot == GSavedSlot && NowS - GSavedAt < 1.6)
		{
			const float A = FMath::Clamp(float((1.6 - (NowS - GSavedAt)) / 0.4), 0.0f, 1.0f);
			const FWbRect Td(Pr.X + Pr.W * 0.5f - 30.0f, Pr.Y + Pr.H * 0.5f - 30.0f, 60.0f, 60.0f);
			if (GWbTicket) { D.Fill(Td.Inset(-6.0f), D.L.CardSolid.MulA(0.85f * A), 36.0f); D.Stamp(Td.X + 30.0f, Td.Y + 30.0f, 60.0f, A); }     // ticket: stamped
			else
			{
				D.Fill(Td, D.L.Accent.MulA(A), 30.0f);
				BoldIcon(TEXT("check"), Td.X + 16.0f, Td.Y + 16.0f, 28.0f, FWbCol(1, 1, 1, A));
			}
		}
		else if (!bAsk && bHov)
		{
			// what a click does, on the picture
			const FWbRect Pd(Pr.X + Pr.W * 0.5f - 26.0f, Pr.Y + Pr.H * 0.5f - 26.0f, 52.0f, 52.0f);
			D.Fill(Pd, D.L.Accent.MulA(0.92f), 26.0f);
			BoldIcon(GSaving ? FName(TEXT("save")) : FName(TEXT("play")), Pd.X + 14.0f, Pd.Y + 14.0f, 24.0f, FWbCol(1, 1, 1, 1));
		}
		CtlEnd();
		if (bAsk)
		{
			// the one question, on the card itself: the picture quiet, the bin (or the disc: write over it), a tick and a cross
			D.FillR(Pr, D.L.CardSolid.WithA(0.84f), FVector4f(Rad, Rad, 0.0f, 0.0f));
			D.Stroke(GWbTicket ? R.Inset(-1.0f) : R, GAskDelete ? D.L.Neg : D.L.Accent, Rad, 2.0f, false);
			const float Cy = Pr.Y + Pr.H * 0.5f;
			const FWbCol Qc = GAskDelete ? D.L.Neg : D.L.Accent;
			BoldIcon(GAskDelete ? FName(TEXT("trash")) : FName(TEXT("save")), Pr.X + Pr.W * 0.5f - 22.0f, Cy - 56.0f, 44.0f, Qc);
			const float Rr = 22.0f;
			{
				const FWbRect Yr(Pr.X + Pr.W * 0.5f - 2 * Rr - 12.0f, Cy + 6.0f, 2 * Rr, 2 * Rr);
				const EWbLook Ys = H.Hit(TEXT("saves_yes"), Yr, false, false);
				CtlBegin(Yr);
				for (const FWbShadowLayer& L : D.L.ShadowTight) { D.Shadow(Yr, L, Rr); }
				D.Fill(Yr, Ys == EWbLook::Hover || Ys == EWbLook::Pressed ? Qc : Qc.MulA(0.9f), Rr);
				BoldIcon(TEXT("check"), Yr.X + 11.0f, Yr.Y + 11.0f, 22.0f, FWbCol(1, 1, 1, 1));
				CtlEnd();
				Tip(TEXT("saves_yes"), Yr, GAskDelete ? TEXT("Delete") : TEXT("Save here"), TEXT("Enter"));
			}
			Round(FName(TEXT("saves_no")), Pr.X + Pr.W * 0.5f + Rr + 12.0f, Cy + 6.0f + Rr, Rr, TEXT("close"), false, true, TEXT("Cancel"), TEXT("Esc"));
		}
		else { Round(FName(*FString::Printf(TEXT("saves_ask_delete_%d"), Sv.Slot)), R.R() - 23.0f, R.Y + 23.0f, 13.0f, TEXT("trash"), false, true, TEXT("Delete"), FString()); }
	}
	D.PopClip();
	// no save at all (loading): the disc alone, pale
	if (N == 0)
	{
		const FWbRect Er(Cr.X + Cr.W * 0.5f - 40.0f, Cr.Y + HeadH + (Cr.H - HeadH) * 0.5f - 46.0f, 80.0f, 80.0f);
		D.Icon(TEXT("save"), Er.X + 16.0f, Er.Y + 16.0f, 48.0f, D.L.Ink3.MulA(0.7f));
	}
	ArriveEnd();
}
