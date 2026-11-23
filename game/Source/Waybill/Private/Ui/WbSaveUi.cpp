// Step 2b (ui-age): the screen of saves and the quiet autosave mark. See Ui/WbSaveUi.h.
// Every save is a card: the picture of the map at that time, under it the age (its numeral on a small plate), the
// time played (a clock and h:mm) and when it was saved (day-month and the time, numbers only). The game's own saves
// carry a small turning-arrows badge; the latest save a teal dot. To load, a click on a card. To save by hand, the
// first card is a plus (a new slot) and a click on a slot asks once before it is overwritten. The bin in a card's
// corner asks once before it deletes: the card itself turns to the question (the bin or the disc, a tick and a
// cross). No sentence anywhere.
#include "Ui/WbSaveUi.h"
#include "Ui/WbPanels.h"
#include "Ui/WbUiLang.h"
#include "WbChain.h"
#include "WbGame.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "InputCoreTypes.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	const float CardW = 304.0f, PicH = 171.0f, CardH = PicH + 58.0f, Gap = 18.0f, Pad = 28.0f, HeadH = 76.0f;
	const TCHAR* Roman[] = { TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V"), TEXT("VI") };

	bool GOpen = false, GSaving = false;
	int32 GAsk = -1;            // the slot a question is asked about (-1 none)
	bool GAskDelete = false;    // the question: delete it (else: overwrite it)
	float GScroll = 0.0f;
	double GOpenedAt = 0.0;
	double GSavedAt = -1e9;     // a save by hand just made: the tick on its card
	int32 GStandIn = 0;         // scripts only (action save_standin_<n>): n made-up saves, to judge the screen without files

	// the small pictures beside the saves, loaded once per file and time stamp
	struct FThumb { TStrongObjectPtr<UTexture2D> Tex; FDateTime Stamp; bool bTried = false; };
	TMap<FString, FThumb> GThumbs;

	UTexture2D* Thumb(const FString& Path)
	{
		if (Path.IsEmpty()) { return nullptr; }
		FThumb& T = GThumbs.FindOrAdd(Path);
		const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*Path);
		if (!T.bTried || T.Stamp != Stamp)
		{
			T.bTried = true;
			T.Stamp = Stamp;
			T.Tex.Reset(Stamp == FDateTime::MinValue() ? nullptr : FImageUtils::ImportFileAsTexture2D(Path));
		}
		return T.Tex.Get();
	}

	FString Played(double Seconds)
	{
		const int32 M = FMath::Max(0, int32(Seconds / 60.0));
		return FString::Printf(TEXT("%d:%02d"), M / 60, M % 60);
	}
}

bool FWbSaveUi::IsOpen() { return GOpen; }

void FWbSaveUi::Open(bool bSaving)
{
	GOpen = true;
	GSaving = bSaving;
	GAsk = -1;
	GScroll = 0.0f;
	GOpenedAt = FPlatformTime::Seconds();
}

void FWbSaveUi::Close()
{
	GOpen = false;
	GAsk = -1;
}

void FWbSaveUi::Wheel(float Delta) { GScroll -= Delta * 90.0f; }

bool FWbSaveUi::Action(UWbGame* Game, const FString& S)
{
	if (S == TEXT("save_screen"))
	{
		// by hand, from play only (the title has nothing to save)
		if (Game->InGame()) { if (GOpen && GSaving) { Close(); } else { Open(true); } }
		return true;
	}
	if (S.StartsWith(TEXT("save_standin_"))) { GStandIn = FCString::Atoi(*S.RightChop(13)); return true; }
	if (S == TEXT("menu_load") || S == TEXT("load_screen")) { if (GOpen && !GSaving) { Close(); } else { Open(false); } return true; }
	if (!GOpen) { return false; }
	if (S == TEXT("save_close")) { Close(); return true; }
	if (S == TEXT("save_no")) { GAsk = -1; return true; }
	if (S == TEXT("save_yes"))
	{
		if (GAsk >= 0)
		{
			if (GAskDelete) { WbAge::SaveDelete(Game, GAsk); }
			else { WbAge::SaveInto(Game, GAsk); GSavedAt = FPlatformTime::Seconds(); }
		}
		GAsk = -1;
		return true;
	}
	if (S == TEXT("save_new")) { if (GSaving) { WbAge::SaveInto(Game, -1); GSavedAt = FPlatformTime::Seconds(); } return true; }
	if (S.StartsWith(TEXT("save_delete_"))) { GAsk = FCString::Atoi(*S.RightChop(12)); GAskDelete = true; return true; }
	if (S.StartsWith(TEXT("save_pick_")))
	{
		const int32 Slot = FCString::Atoi(*S.RightChop(10));
		if (GSaving) { GAsk = Slot; GAskDelete = false; }     // a slot that holds a save: ask once before it is overwritten
		else { Close(); WbAge::SaveLoad(Game, Slot); }
		return true;
	}
	return false;
}

bool FWbSaveUi::Key(UWbGame* Game, const FKey& K, bool bCtrl)
{
	if (bCtrl && K == EKeys::S) { Action(Game, TEXT("save_screen")); return true; }
	if (!GOpen) { return false; }
	if (K == EKeys::Escape) { if (GAsk >= 0) { GAsk = -1; } else { Close(); } return true; }
	if (K == EKeys::Enter && GAsk >= 0) { Action(Game, TEXT("save_yes")); return true; }
	return true;     // nothing under the screen takes a key
}

void FWbPanels::SaveScreen()
{
	const double NowS = FPlatformTime::Seconds();
	// ---- the quiet mark: the game saves itself (in play, bottom right; never over the screen of saves) ----
	double Since = 0.0;
	if (!GOpen && Game->GetScreen() == EWbScreen::None && WbAge::Autosaving(Game, Since))
	{
		// in 0.2 s, turning arrows while it writes and a moment after, a tick, out: under three seconds in all
		const float In = FMath::Clamp(float(Since / 0.2), 0.0f, 1.0f), Out = FMath::Clamp(float((2.8 - Since) / 0.5), 0.0f, 1.0f);
		const float A = FMath::Min(In, Out);
		if (A > 0.01f)
		{
			const float S = 34.0f;
			const FWbRect R(H.W - D.L.Margin - S, H.H - D.L.BarBottom - S, S, S);
			D.PushXf(FVector2f(0.0f, (1.0f - In) * 8.0f), 1.0f, FVector2f(R.X + S * 0.5f, R.Y + S * 0.5f), A * 0.92f);
			for (const FWbShadowLayer& L : D.L.ShadowTight) { D.Shadow(R, L, S * 0.5f); }
			D.Fill(R, D.L.CardSolid, S * 0.5f);
			D.Stroke(R, D.L.Edge, S * 0.5f);
			const bool bDone = Since > 1.4;
			BoldIcon(bDone ? FName(TEXT("check")) : FName(TEXT("save")), R.X + 8.0f, R.Y + 8.0f, S - 16.0f, bDone ? D.L.Accent : D.L.Ink2);
			D.PopXf();
		}
	}
	if (!GOpen) { return; }

	// ---- the screen ----
	TArray<FWbAgeSave> All = WbAge::Saves(Game);
	for (int32 i = 0; i < GStandIn; ++i)
	{
		FWbAgeSave Sv;
		Sv.Slot = 100 + i; Sv.bAuto = i % 3 == 0; Sv.Age = i == 5 ? 1 : 0; Sv.PlayedSeconds = 600.0 + 4300.0 * (GStandIn - i); Sv.bLatest = i == 0 && All.Num() == 0;
		Sv.When = FDateTime::Now() - FTimespan::FromMinutes(7.0 + 190.0 * i);
		All.Add(Sv);
	}
	// saving by hand: the slots made by hand (the game's own saves are not written over); loading: all, newest first
	TArray<FWbAgeSave> Rows;
	for (const FWbAgeSave& Sv : All) { if (!GSaving || !Sv.bAuto) { Rows.Add(Sv); } }
	Rows.Sort([](const FWbAgeSave& A, const FWbAgeSave& B) { return A.When > B.When; });
	const int32 Extra = GSaving ? 1 : 0;      // the plus card
	const int32 N = Rows.Num() + Extra;
	const FWbRect Screen(0.0f, 0.0f, H.W, H.H);
	const float Arrive = FMath::Clamp(float((NowS - GOpenedAt) / 0.16), 0.0f, 1.0f);
	D.Fill(Screen, D.L.Scrim.MulA(1.35f * Arrive));
	H.Panes.Add(Screen);
	const int32 Cols = FMath::Clamp(N, 3, FMath::Max(3, FMath::Min(5, int32((H.W - 2 * 80.0f - 2 * Pad + Gap) / (CardW + Gap)))));
	const int32 NRows = FMath::Max(1, (N + Cols - 1) / Cols);
	const float GridW = Cols * CardW + (Cols - 1) * Gap, GridH = NRows * CardH + (NRows - 1) * Gap;
	const float MaxH = H.H - 2 * 70.0f;
	const float Cw = GridW + 2 * Pad, Ch = FMath::Min(MaxH, HeadH + GridH + Pad);
	const FWbRect Cr((H.W - Cw) * 0.5f, FMath::RoundToFloat((H.H - Ch) * 0.46f + (1.0f - Arrive) * 10.0f), Cw, Ch);
	D.PushXf(FVector2f(0, 0), 1.0f, FVector2f(0, 0), Arrive);
	D.Card(Cr, -1.0f, true);
	D.Fill(Cr.Inset(1.0f), D.L.CardSolid, D.L.Radius - 1.0f);
	D.FillR(FWbRect(Cr.X + 1.0f, Cr.Y + HeadH - 10.0f, Cr.W - 2.0f, Cr.H - HeadH + 9.0f), D.L.WellPress.MulA(0.55f), FVector4f(0.0f, 0.0f, D.L.Radius - 1.0f, D.L.Radius - 1.0f));
	// the head: what this screen does, as its symbol on a teal disc (save: the disc; load: the open folder's stand-in,
	// play), the count of saves, the close button
	{
		const FWbRect Hd(Cr.X + Pad, Cr.Y + 15.0f, 44.0f, 44.0f);
		D.Fill(Hd, D.L.Accent, 22.0f);
		BoldIcon(GSaving ? FName(TEXT("save")) : FName(TEXT("play")), Hd.X + 11.0f, Hd.Y + 11.0f, 22.0f, FWbCol(1, 1, 1, 1));
		Tip(TEXT("save_head"), Hd, GSaving ? TEXT("Save") : TEXT("Load"), GSaving ? TEXT("Ctrl+S") : FString());
		D.TextBox(Hd.R() + 14.0f, Hd.Y, Hd.H, FString::FromInt(Rows.Num()), D.L.Number(22.0f), D.L.Ink);
		Round(FName(TEXT("save_close")), Cr.R() - 26.0f, Cr.Y + 26.0f, 14.0f, TEXT("close"), false, true, TEXT("Close"), TEXT("Esc"));
	}
	const float ViewH = Cr.H - HeadH - Pad * 0.5f;
	GScroll = FMath::Clamp(GScroll, 0.0f, FMath::Max(0.0f, GridH - ViewH + 8.0f));
	const float Ox = Cr.X + Pad, Oy = Cr.Y + HeadH - GScroll;
	D.PushClip(FWbRect(Cr.X + 2.0f, Cr.Y + HeadH - 9.0f, Cr.W - 4.0f, Cr.H - HeadH + 7.0f));
	for (int32 i = 0; i < N; ++i)
	{
		const FWbRect R(Ox + (i % Cols) * (CardW + Gap), Oy + (i / Cols) * (CardH + Gap), CardW, CardH);
		if (R.B() < Cr.Y + HeadH - 10.0f || R.Y > Cr.B()) { continue; }
		const float Rad = D.L.Radius;
		if (i < Extra)
		{
			// a new slot: a plus on a quiet card (what is saved is the game as it stands)
			const EWbLook S = H.Hit(TEXT("save_new"), R, false, false);
			const bool bHov = S == EWbLook::Hover || S == EWbLook::Pressed;
			for (const FWbShadowLayer& L : bHov ? D.L.ShadowLift : D.L.Shadow) { D.Shadow(R, L, Rad); }
			D.Fill(R, bHov ? D.L.WellHover : D.L.Card, Rad);
			D.Stroke(R, bHov ? D.L.Accent : D.L.Edge, Rad, bHov ? 2.0f : 1.0f, !bHov);
			const FWbRect Pd(R.X + R.W * 0.5f - 34.0f, R.Y + R.H * 0.5f - 34.0f, 68.0f, 68.0f);
			D.Fill(Pd, bHov ? D.L.Accent : D.L.AccentWash, 34.0f);
			BoldIcon(TEXT("plus"), Pd.X + 18.0f, Pd.Y + 18.0f, 32.0f, bHov ? FWbCol(1, 1, 1, 1) : D.L.Accent);
			Tip(TEXT("save_new"), R, TEXT("New save"), FString());
			continue;
		}
		const FWbAgeSave& Sv = Rows[i - Extra];
		const bool bAsk = GAsk == Sv.Slot;
		const FName Id(*FString::Printf(TEXT("save_pick_%d"), Sv.Slot));
		const EWbLook S = bAsk ? EWbLook::Normal : H.Hit(Id, R, false, false);
		const bool bHov = !bAsk && (S == EWbLook::Hover || S == EWbLook::Pressed);
		for (const FWbShadowLayer& L : bHov || bAsk ? D.L.ShadowLift : D.L.Shadow) { D.Shadow(R, L, Rad); }
		D.Fill(R, bHov ? D.L.WellHover : D.L.CardSolid, Rad);
		// the picture of the map at that time (cover-fit); none: the age's plate on a pale well
		const FWbRect Pr(R.X, R.Y, R.W, PicH);
		if (UTexture2D* Tex = Thumb(Sv.Picture))
		{
			const float Pa = float(Tex->GetSizeX()) / FMath::Max(1, Tex->GetSizeY()), Sa = Pr.W / Pr.H;
			FBox2f Uv(FVector2f(0, 0), FVector2f(1, 1));
			if (Sa > Pa) { const float V = Pa / Sa; Uv = FBox2f(FVector2f(0, 0.5f - V * 0.5f), FVector2f(1, 0.5f + V * 0.5f)); }
			else { const float U = Sa / Pa; Uv = FBox2f(FVector2f(0.5f - U * 0.5f, 0), FVector2f(0.5f + U * 0.5f, 1)); }
			D.Image(Tex, Pr, FWbCol(1, 1, 1, 1), Uv, FVector4f(Rad, Rad, 0.0f, 0.0f), true);
		}
		else
		{
			D.FillR(Pr, D.L.WellPress, FVector4f(Rad, Rad, 0.0f, 0.0f));
			Pic(TEXT("pic_two_towns"), FWbRect(Pr.X + Pr.W * 0.5f - 60.0f, Pr.Y + Pr.H * 0.5f - 60.0f, 120.0f, 120.0f), 0.8f);
		}
		D.Fill(FWbRect(R.X, Pr.B(), R.W, 1.0f), D.L.Edge);
		D.Stroke(R, bHov ? D.L.Accent : D.L.Edge, Rad, bHov ? 2.0f : 1.0f, !bHov);
		// on the picture: the game's own save (turning arrows) top left; the latest a teal dot beside it
		{
			float Bx = R.X + 10.0f;
			if (Sv.bAuto)
			{
				const FWbRect Bd(Bx, R.Y + 10.0f, 26.0f, 26.0f);
				D.Fill(Bd, D.L.CardSolid.WithA(0.92f), 13.0f);
				BoldIcon(TEXT("rotate"), Bd.X + 5.0f, Bd.Y + 5.0f, 16.0f, D.L.Ink2);
				Tip(FName(*FString::Printf(TEXT("save_auto_%d"), Sv.Slot)), Bd, TEXT("Saved by the game"), FString());
				Bx += 32.0f;
			}
			if (Sv.bLatest) { D.NewDot(Bx + 8.0f, R.Y + 23.0f, 7.0f); }
		}
		// under it: the age on a small plate, the time played, when
		{
			const float By = Pr.B() + 1.0f, Bh = R.H - PicH - 1.0f;
			const int32 Age = FMath::Clamp(Sv.Age, 0, 5);
			const FWbRect Ap(R.X + 12.0f, By + (Bh - 32.0f) * 0.5f, 44.0f, 32.0f);
			D.Fill(Ap, D.L.AccentWash, 16.0f);
			D.Stroke(Ap, D.L.Accent, 16.0f, 1.5f, false);
			D.TextBox(Ap.X, Ap.Y, Ap.H, Roman[Age], D.L.Number(16.0f), D.L.Accent, Ap.W, 0.5f);
			Tip(FName(*FString::Printf(TEXT("save_age_%d"), Sv.Slot)), Ap, FString::Printf(TEXT("Age %s"), Roman[Age]), FString());
			const FWbFont Nf = D.L.Number(14.5f);
			float Tx = Ap.R() + 14.0f;
			BoldIcon(TEXT("time"), Tx, By + (Bh - 17.0f) * 0.5f, 17.0f, D.L.Ink2);
			const float Pw = D.TextBox(Tx + 22.0f, By, Bh, Played(Sv.PlayedSeconds), Nf, D.L.Ink);
			Tip(FName(*FString::Printf(TEXT("save_played_%d"), Sv.Slot)), FWbRect(Tx, By + 8.0f, Pw + 24.0f, Bh - 16.0f), TEXT("Time played"), FString());
			// when: the day and month, then the time, numbers only
			const FString Day = FString::Printf(TEXT("%d-%d"), Sv.When.GetDay(), Sv.When.GetMonth()), Hm = FString::Printf(TEXT("%d:%02d"), Sv.When.GetHour(), Sv.When.GetMinute());
			const float Hw = D.TextW(Hm, Nf);
			D.TextBox(R.R() - 12.0f - Hw, By, Bh, Hm, Nf, D.L.Ink);
			D.TextBox(R.R() - 12.0f - Hw - 8.0f - 60.0f, By, Bh, Day, D.L.Number(13.0f), D.L.Ink2, 60.0f, 1.0f);
		}
		// just saved into: a teal tick over the picture for a moment
		if (GSaving && Sv.bLatest && NowS - GSavedAt < 1.6)
		{
			const float A = FMath::Clamp(float((1.6 - (NowS - GSavedAt)) / 0.4), 0.0f, 1.0f);
			const FWbRect Td(Pr.X + Pr.W * 0.5f - 30.0f, Pr.Y + Pr.H * 0.5f - 30.0f, 60.0f, 60.0f);
			D.Fill(Td, D.L.Accent.MulA(A), 30.0f);
			BoldIcon(TEXT("check"), Td.X + 16.0f, Td.Y + 16.0f, 28.0f, FWbCol(1, 1, 1, A));
		}
		if (bAsk)
		{
			// the one question, on the card itself: the picture quiet, the bin (or the disc: write over it), a tick and a cross
			D.FillR(Pr, D.L.CardSolid.WithA(0.82f), FVector4f(Rad, Rad, 0.0f, 0.0f));
			D.Stroke(R, GAskDelete ? D.L.Neg : D.L.Accent, Rad, 2.0f, false);
			const float Cy = Pr.Y + Pr.H * 0.5f;
			const FWbCol Qc = GAskDelete ? D.L.Neg : D.L.Accent;
			BoldIcon(GAskDelete ? FName(TEXT("trash")) : FName(TEXT("save")), Pr.X + Pr.W * 0.5f - 22.0f, Cy - 52.0f, 44.0f, Qc);
			const FWbCol White(1, 1, 1, 1);
			const float Rr = 22.0f;
			{
				const FWbRect Yr(Pr.X + Pr.W * 0.5f - 2 * Rr - 12.0f, Cy + 8.0f, 2 * Rr, 2 * Rr);
				const EWbLook Ys = H.Hit(TEXT("save_yes"), Yr, false, false);
				for (const FWbShadowLayer& L : D.L.ShadowTight) { D.Shadow(Yr, L, Rr); }
				D.Fill(Yr, Ys == EWbLook::Hover || Ys == EWbLook::Pressed ? Qc : Qc.MulA(0.9f), Rr);
				BoldIcon(TEXT("check"), Yr.X + 11.0f, Yr.Y + 11.0f, 22.0f, White);
				Tip(TEXT("save_yes"), Yr, GAskDelete ? TEXT("Delete") : TEXT("Save here"), TEXT("Enter"));
			}
			Round(FName(TEXT("save_no")), Pr.X + Pr.W * 0.5f + Rr + 12.0f, Cy + 8.0f + Rr, Rr, TEXT("close"), false, true, TEXT("Cancel"), TEXT("Esc"));
		}
		else if (bHov || FWbRect(R.R() - 44.0f, R.Y, 44.0f, 44.0f).Contains(H.MouseRef))
		{
			// what a click does, on the picture; and the bin in the corner
			const FWbRect Pd(Pr.X + Pr.W * 0.5f - 26.0f, Pr.Y + Pr.H * 0.5f - 26.0f, 52.0f, 52.0f);
			D.Fill(Pd, D.L.Accent.MulA(0.92f), 26.0f);
			BoldIcon(GSaving ? FName(TEXT("save")) : FName(TEXT("play")), Pd.X + 14.0f, Pd.Y + 14.0f, 24.0f, FWbCol(1, 1, 1, 1));
		}
		if (!bAsk) { Round(FName(*FString::Printf(TEXT("save_delete_%d"), Sv.Slot)), R.R() - 23.0f, R.Y + 23.0f, 13.0f, TEXT("trash"), false, true, TEXT("Delete"), FString()); }
	}
	D.PopClip();
	// no save at all (loading): the empty well says so with the disc alone
	if (N == 0)
	{
		const FWbRect Er(Cr.X + Cr.W * 0.5f - 40.0f, Cr.Y + HeadH + (Cr.H - HeadH) * 0.5f - 46.0f, 80.0f, 80.0f);
		D.Icon(TEXT("save"), Er.X + 16.0f, Er.Y + 16.0f, 48.0f, D.L.Ink3.MulA(0.7f));
	}
	D.PopXf();
}
