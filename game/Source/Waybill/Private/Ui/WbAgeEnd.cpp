// ui-alive (2b, the playtest's finding 6): the end of the age. After the gate's medallion a card stays in the middle of
// the view until the player closes it: the age's door with its nodes ticked, what the company did in the age as
// pictures with numbers, the next age as the tree shows it (a picture under a padlock: it does not exist yet), and one
// button, play on. The world runs on behind it, softly dimmed. Afterwards the goal card's place holds a small closed-age
// mark (the door, 10 of 10) that opens the card again. Words: the title only; every number has its hover name.

#include "Ui/WbHud.h"
#include "WbChain.h"
#include "WbCommon.h"
#include "WbCore.h"
#include "WbGame.h"

namespace
{
	const TCHAR* GAgeRoman[] = { TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V"), TEXT("VI") };

	const FWbAge* AgeAt(const FWbChain& Ch, int32 Index) { return Ch.Ages().IsValidIndex(Index) ? &Ch.Ages()[Index] : nullptr; }

	/** The last age whose gate opened (-1: none). */
	int32 DoneAge(const FWbChain& Ch)
	{
		int32 Out = -1;
		for (const FWbAge& A : Ch.Ages()) { if (A.bDone) { Out = A.Index; } }
		return Out;
	}

	int64 MadeOf(const TArray<int64>& Made, const FWbChain& Ch, const TCHAR* Id)
	{
		for (const FWbGood& G : Ch.Goods()) { if (G.Id == FName(Id)) { return Made.IsValidIndex(G.Index) ? Made[G.Index] : 0; } }
		return 0;
	}
}

void FWbHud::AgeCard(bool bOpen, int32 Age)
{
	if (bOpen)
	{
		const int32 Last = DoneAge(Game->Chain());
		const int32 A = Age >= 0 && Age <= Last ? Age : Last;
		if (A < 0) { return; }
		AgeCardAge = A;
		if (!bAgeCard) { AgeCardT = 0.0f; UiSound(WbUiSnd::TrayOpen); }
		bAgeCard = true;
	}
	else if (bAgeCard) { bAgeCard = false; UiSound(WbUiSnd::TrayClose); }
	bAgeCardPending = false;
}

// ------------------------------------------------------------------------------------------------ the mark

void FWbHud::AgeMark()
{
	const FWbChain& Ch = Game->Chain();
	const int32 Ai = DoneAge(Ch);
	if (Ai < 0 || !Game->InGame()) { AgeMarkRect = FWbRect(); return; }
	const FWbLook& L = D.L;
	// where the goal card stood: a small card, the door with the age's numeral, a tick and 10 / 10
	const float Mh = 92.0f, Mw = 206.0f;
	const FWbRect R(L.Margin - 6.0f, FMath::RoundToFloat(H - L.BarBottom - Mh), Mw, Mh);
	AgeMarkRect = R;
	const bool bShow = !bAgeCardPending;     // (it comes when the medallion lands, not before)
	if (!bShow) { return; }
	const FName Id(TEXT("age_card_open"));
	const FWbArrive Arrive(D, WbKey(TEXT("age_mark"), Ai), R, EWbArrive::FromLeft);
	const EWbLook S = Hit(Id, R, bAgeCard);
	D.BeginControl(R);
	D.Card(R, -1.0f, S == EWbLook::Hover);
	Panes.Add(R);
	// the door: an arched frame in teal, the numeral inside
	const FWbRect Dr(R.X + 12.0f, R.Y + 10.0f, 52.0f, R.H - 20.0f);
	const float Arch = Dr.W * 0.5f;
	D.FillR(Dr, L.Accent, FVector4f(Arch, Arch, 3.0f, 3.0f));
	const FWbRect In = Dr.Inset(4.0f, 4.0f, 4.0f, 0.0f);
	D.FillR(In, L.CardSolid, FVector4f(Arch - 4.0f, Arch - 4.0f, 0.0f, 0.0f));
	D.FillR(In, L.AccentWash.MulA(0.7f), FVector4f(Arch - 4.0f, Arch - 4.0f, 0.0f, 0.0f));
	D.TextBox(Dr.X, Dr.Y + 18.0f, 30.0f, GAgeRoman[FMath::Clamp(Ai, 0, 5)], L.Number(22.0f), L.Accent, Dr.W, 0.5f);
	// the tick badge on the door
	const FWbRect Bd(Dr.R() - 14.0f, Dr.B() - 22.0f, 24.0f, 24.0f);
	if (GWbTicket) { D.Fill(Bd.Inset(-1.0f), L.CardSolid, 13.0f); D.Stamp(Bd.X + 12.0f, Bd.Y + 12.0f, 26.0f); }     // ticket: the age stamped done
	else
	{
		D.Fill(Bd, L.Accent, 12.0f);
		D.Stroke(Bd, L.CardSolid, 12.0f, 2.0f, false);
		D.IconBold(TEXT("check"), Bd.X + 4.0f, Bd.Y + 4.0f, 16.0f, FWbCol(1, 1, 1, 1));
	}
	// 10 / 10 and a full bar
	const FWbAge* A = AgeAt(Ch, Ai);
	const int32 Open = A ? A->NodesOpen : 0, Total = A ? FMath::Max(A->NodesTotal, A->NodesOpen) : 0;
	const float Tx = Dr.R() + 22.0f, Tw = R.R() - 14.0f - Tx;
	D.Picture(TEXT("deed_nodes"), FWbRect(Tx, R.Y + 14.0f, 30.0f, 30.0f));
	D.TextBox(Tx + 36.0f, R.Y + 14.0f, 30.0f, FString::Printf(TEXT("%d / %d"), Open, Total), L.Number(19.0f), L.Ink, Tw - 36.0f, 0.0f);
	D.Progress(FWbRect(Tx, R.Y + 56.0f, Tw, L.ProgressH), 1.0f, 1.0f, WbKey(TEXT("age_mark_bar"), Ai));
	D.EndControl();
	Tip(Id, R, A ? A->Name : FString(), FString());
}

// ------------------------------------------------------------------------------------------------ the card

void FWbHud::AgeEnd(float Dt)
{
	FWbChain& Ch = Game->Chain();
	const FWbLook& L = D.L;
	// it opens by itself once the gate's medallion has landed (with motion off: at once)
	if (bAgeCardPending)
	{
		bool bCheer = false;
		for (const FCheer& C : Cheers) { bCheer |= C.Kind == EWbCheer::Age; }
		if (!bCheer) { AgeCard(true); }
	}
	if (bAgeCard && (DoneAge(Ch) < 0 || !Game->InGame())) { bAgeCard = false; }     // a save from before the gate was loaded
	// the world behind it, softly dimmed (eased in and out)
	const float Dim = D.M.To(WbKey(TEXT("age_scrim")), bAgeCard ? 1.0f : 0.0f, 70.0f);
	if (Dim > 0.01f) { D.Fill(FWbRect(0.0f, 0.0f, W, H), FWbCol::Hex(0x201C14, 0.3f * Dim)); }
	if (!bAgeCard) { return; }
	AgeCardT += Dt;
	const float T = D.M.bOn ? AgeCardT : 100.0f;
	const FWbAge* A = AgeAt(Ch, AgeCardAge);
	const FWbAge* Next = AgeAt(Ch, AgeCardAge + 1);
	const FWbNode* Gate = A && Ch.Nodes().IsValidIndex(A->Gate) ? &Ch.Nodes()[A->Gate] : nullptr;
	TArray<const FWbNode*> Others;
	for (const FWbNode& N : Ch.Nodes()) { if (!N.bGate && N.Age == AgeCardAge && N.State != EWbNodeState::Later) { Others.Add(&N); } }
	if (Gate) { Others.Add(Gate); }     // the door itself is the tenth: ten ticks for 10 / 10

	// ---- what the company did in the age: the core's totals (made, loaded, carried), its trains and stations, the
	// largest town and the time the game has run
	const wbg::AgeTotalsInfo Tot = Game->Core().age_totals();
	TArray<int64> Made;
	for (int64 V : Tot.made) { Made.Add(V); }
	struct FFact { FName Picture; FName Icon; int64 Value; FString Name; bool bTime; };
	TArray<FFact> Facts;
	Facts.Add({ TEXT("good_timber"), TEXT("plus"), MadeOf(Made, Ch, TEXT("timber")), TEXT("Timber made"), false });
	Facts.Add({ TEXT("good_coal"), TEXT("plus"), MadeOf(Made, Ch, TEXT("coal")), TEXT("Coal loaded"), false });
	Facts.Add({ TEXT("good_iron"), TEXT("plus"), MadeOf(Made, Ch, TEXT("iron")), TEXT("Iron made"), false });
	Facts.Add({ TEXT("deed_passengers"), TEXT("home"), MadeOf(Made, Ch, TEXT("passengers")), TEXT("Passengers carried"), false });
	Facts.Add({ TEXT("deed_trains"), TEXT("flag"), int64(Tot.trains), TEXT("Trains"), false });
	Facts.Add({ TEXT("deed_stations"), TEXT("flag"), int64(Tot.stations), TEXT("Stations"), false });
	const FWbTown* Big = nullptr;
	for (const FWbTown& Tw : Ch.Towns()) { if (!Big || Tw.Houses > Big->Houses) { Big = &Tw; } }
	Facts.Add({ Big ? Big->Picture : FName(TEXT("town_village")), TEXT("home"), Big ? int64(Big->Houses) : 0, Big ? Big->Name : FString(TEXT("Houses")), false });
	Facts.Add({ NAME_None, TEXT("time"), int64(Tot.ticks / 30), TEXT("Time played"), true });

	// ---- the card: title; the door, the facts, the next age; play on
	const float Pad = 30.0f, DoorW = 214.0f, TileW = 128.0f, TileH = 142.0f, Gap = 14.0f, NextW = 150.0f;
	const float GridW = 4.0f * TileW + 3.0f * Gap, BodyH = 2.0f * TileH + Gap;
	const float Cw = Pad + DoorW + 36.0f + GridW + 36.0f + NextW + Pad, Chh = 84.0f + BodyH + 104.0f;
	const FWbRect R(FMath::RoundToFloat((W - Cw) * 0.5f), FMath::RoundToFloat(FMath::Max(20.0f, (H - L.BarBottom - Chh) * 0.5f)), Cw, Chh);
	const FWbArrive Arrive(D, WbKey(TEXT("age_card"), AgeCardAge), R, EWbArrive::Rise);
	D.Card(R, -1.0f, true);
	Panes.Add(R);
	D.TextBox(R.X, R.Y + 24.0f, 36.0f, A ? A->Name + TEXT(" is done") : FString(TEXT("The age is done")), L.Head(26.0f), L.Ink, R.W, 0.5f);
	const float By = R.Y + 84.0f;

	// the door of the age: an arch in teal, its numeral, the gate's picture, every node of the age ticked one by one
	{
		const FWbRect Dr(R.X + Pad, By, DoorW, BodyH);
		const float Arch = Dr.W * 0.5f;
		D.FillR(Dr, L.Accent, FVector4f(Arch, Arch, L.Radius, L.Radius));
		const FWbRect In = Dr.Inset(7.0f, 7.0f, 7.0f, 0.0f);
		D.FillR(In, L.CardSolid, FVector4f(Arch - 7.0f, Arch - 7.0f, 0.0f, 0.0f));
		D.FillR(In, L.AccentWash.MulA(0.6f), FVector4f(Arch - 7.0f, Arch - 7.0f, 0.0f, 0.0f));
		D.FillR(FWbRect(Dr.X - 10.0f, Dr.B() - 8.0f, Dr.W + 20.0f, 8.0f), L.Accent, FVector4f(3.0f, 3.0f, L.Radius, L.Radius));
		const FWbRect Nr(Dr.X + Dr.W * 0.5f - 32.0f, Dr.Y + 26.0f, 64.0f, 64.0f);
		D.Fill(Nr, L.Accent, 32.0f);
		D.TextBox(Nr.X, Nr.Y, Nr.H, GAgeRoman[FMath::Clamp(AgeCardAge, 0, 5)], L.Number(28.0f), FWbCol(1, 1, 1, 1), Nr.W, 0.5f);
		if (Gate) { D.PictureOr(Gate->Picture, TEXT("flag"), FWbRect(Dr.X + 36.0f, Nr.B() + 4.0f, Dr.W - 72.0f, 80.0f)); }
		// the nodes: their pictures in small round wells, each ticked as the card opens
		const float Ds = 30.0f, G = 6.0f;
		const int32 PerRow = 5, Nn = Others.Num();
		float Y = Nr.B() + 92.0f;
		for (int32 i = 0; i < Nn; ++i)
		{
			const int32 Rw = i / PerRow, InRow = FMath::Min(PerRow, Nn - Rw * PerRow);
			const FWbRect Cr(Dr.X + (Dr.W - (InRow * Ds + (InRow - 1) * G)) * 0.5f + (i % PerRow) * (Ds + G), Y + Rw * (Ds + G), Ds, Ds);
			const float Tk = FMath::Clamp((T - 0.25f - 0.06f * float(i)) / 0.22f, 0.0f, 1.0f);
			const bool bOn = Others[i]->State == EWbNodeState::Open;
			if (GWbTicket)
			{
				// ticket: each node's picture in its small round well, stamped done in ink one after another
				D.Fill(Cr, L.Well, Ds * 0.5f);
				D.Stroke(Cr, L.Edge, Ds * 0.5f, 1.0f);
				D.Picture(Others[i]->Picture, Cr.Inset(3.0f), FWbCol(1, 1, 1, bOn && Tk > 0.0f ? 0.55f : 1.0f), !bOn);
				if (bOn && Tk > 0.0f)
				{
					D.PushXf(FVector2f(0.0f, 0.0f), 1.5f - 0.5f * WbEase::Out(Tk), FVector2f(Cr.X + Ds * 0.5f, Cr.Y + Ds * 0.5f), Tk);
					D.Stamp(Cr.X + Ds * 0.5f, Cr.Y + Ds * 0.5f, Ds * 0.92f);
					D.PopXf();
				}
			}
			else
			{
			D.Fill(Cr, bOn && Tk > 0.0f ? FWbCol::Mix(L.Well, L.Accent, Tk) : L.Well, Ds * 0.5f);
			D.Stroke(Cr, bOn ? L.Accent : L.Edge, Ds * 0.5f, 1.0f);
			if (bOn && Tk > 0.0f)
			{
				D.PushXf(FVector2f(0.0f, 0.0f), 0.6f + 0.4f * WbEase::Back(Tk), FVector2f(Cr.X + Ds * 0.5f, Cr.Y + Ds * 0.5f), Tk);
				D.IconBold(TEXT("check"), Cr.X + 7.0f, Cr.Y + 7.0f, 16.0f, FWbCol(1, 1, 1, 1));
				D.PopXf();
			}
			else { D.Picture(Others[i]->Picture, Cr.Inset(3.0f), FWbCol(1, 1, 1, 1), !bOn); }
			}
			Tip(FName(*FString::Printf(TEXT("age_card_node_%d"), Others[i]->Index)), Cr, Others[i]->Name, FString());
		}
		const int32 Rows = (Nn + PerRow - 1) / PerRow;
		Y += Rows * (Ds + G) + 2.0f;
		const int32 Open = A ? A->NodesOpen : 0, Total = A ? FMath::Max(A->NodesTotal, A->NodesOpen) : Nn;
		D.TextBox(Dr.X, Y, 26.0f, FString::Printf(TEXT("%d / %d"), Open, Total), L.Number(18.0f), L.Accent, Dr.W, 0.5f);
	}

	// the facts: four by two tiles, each a picture over its number; they come in one after another and count up
	{
		const float Gx = R.X + Pad + DoorW + 36.0f;
		for (int32 i = 0; i < Facts.Num(); ++i)
		{
			const FFact& F = Facts[i];
			const FWbRect Tr(Gx + (i % 4) * (TileW + Gap), By + (i / 4) * (TileH + Gap), TileW, TileH);
			const float In = FMath::Clamp((T - 0.15f - 0.07f * float(i)) / 0.25f, 0.0f, 1.0f);
			const float Count = WbEase::Out(FMath::Clamp((T - 0.25f - 0.07f * float(i)) / 0.9f, 0.0f, 1.0f));
			D.PushXf(FVector2f(0.0f, 8.0f * (1.0f - WbEase::Out(In))), 1.0f, FVector2f(Tr.X, Tr.Y), In);
			D.Label(Tr);     // ticket: a luggage label
			const FWbRect Pr(Tr.X + 14.0f, Tr.Y + 12.0f, Tr.W - 28.0f, 78.0f);
			if (F.bTime) { D.IconBold(TEXT("time"), Pr.X + Pr.W * 0.5f - 26.0f, Pr.Y + 13.0f, 52.0f, L.Ink2, 0.8f); }
			else { D.PictureOr(F.Picture, F.Icon, Pr); }
			FString Num;
			if (F.bTime)
			{
				const int64 S = int64(double(F.Value) * Count);
				Num = FString::Printf(TEXT("%lld:%02lld"), S / 3600, (S / 60) % 60);
			}
			else { Num = FWbDraw::Num(int64(double(F.Value) * Count + 0.5)); }
			D.TextBox(Tr.X, Tr.B() - 46.0f, 34.0f, Num, L.Number(24.0f), L.Ink, Tr.W, 0.5f);
			D.PopXf();
			if (Count > 0.0f && Count < 1.0f && In >= 1.0f) { /* the number rolls; nothing else moves */ }
			Tip(FName(*FString::Printf(TEXT("age_card_fact_%d"), i)), Tr, F.Name, FString());
		}
	}

	// the next age, as the tree shows it: its numeral and picture, pale under a padlock (it is not in the game yet)
	{
		const FWbRect Nr(R.R() - Pad - NextW, By + 30.0f, NextW, BodyH - 60.0f);
		if (GWbTicket) { D.Ticket(Nr, L.Card, L.Notch, L.Edge, 1, 1.0f, 3.0f, 0.3f); }     // ticket: the next age's ticket, not yet valid
		else
		{
			D.Fill(Nr, L.Card, L.Radius);
			D.Stroke(Nr, L.Edge, L.Radius, 1.0f);
		}
		const FWbRect Cr(Nr.X + Nr.W * 0.5f - 26.0f, Nr.Y + 18.0f, 52.0f, 52.0f);
		D.Fill(Cr, L.CardSolid, 26.0f);
		D.Stroke(Cr, L.Edge, 26.0f, 1.5f, false);
		D.TextBox(Cr.X, Cr.Y, Cr.H, GAgeRoman[FMath::Clamp(AgeCardAge + 1, 0, 5)], L.Number(22.0f), L.Ink3, Cr.W, 0.5f);
		const FWbRect Pr(Nr.X + 16.0f, Cr.B() + 18.0f, Nr.W - 32.0f, Nr.W - 32.0f);
		D.Picture(Next ? Next->Picture : FName(TEXT("age_2")), Pr, FWbCol(1, 1, 1, 0.9f), true);
		D.Padlock(Pr.X + Pr.W * 0.5f, Pr.Y + Pr.H * 0.5f, 34.0f);
		Tip(TEXT("age_card_next"), Nr, Next ? Next->Name : FString(), FString());
		// the way there: a chevron from the door's side towards it, faint
		D.IconBold(TEXT("chevron_right"), Nr.X - 31.0f, Nr.Y + Nr.H * 0.5f - 13.0f, 26.0f, L.Ink3);
	}

	// play on: one teal button (Esc does the same)
	{
		const FName Id(TEXT("age_card_close"));
		const FWbRect Br(FMath::RoundToFloat(R.X + R.W * 0.5f - 100.0f), R.B() - 28.0f - 56.0f, 200.0f, 56.0f);
		const EWbLook S = Hit(Id, Br);
		D.BeginControl(Br);
		const FWbCol Bc = S == EWbLook::Hover ? FWbCol::Mix(L.Accent, FWbCol(1, 1, 1, 1), 0.08f) : L.Accent;
		for (const FWbShadowLayer& Sl : (S == EWbLook::Hover ? L.ShadowLift : L.Shadow)) { D.Shadow(Br, Sl, GWbTicket ? 4.0f : Br.H * 0.5f); }
		if (GWbTicket)
		{
			// round 2: a teal ticket with a cream printed rule, the play mark in cream
			const FWbCol Cream = FWbCol::Hex(0xF3EAD6);
			D.Ticket(Br, Bc, 8.0f, Bc, 1, 1.0f, 3.0f, 0.6f, &Cream);
			D.IconBold(TEXT("play"), Br.X + Br.W * 0.5f - 15.0f, Br.Y + Br.H * 0.5f - 15.0f, 30.0f, Cream, 0.9f);
		}
		else
		{
			D.Fill(Br, Bc, Br.H * 0.5f);
			D.IconBold(TEXT("play"), Br.X + Br.W * 0.5f - 15.0f, Br.Y + Br.H * 0.5f - 15.0f, 30.0f, FWbCol(1, 1, 1, 1), 0.9f);
		}
		D.EndControl();
		Tip(Id, Br, TEXT("Play on"), TEXT("Esc"));
	}
}
