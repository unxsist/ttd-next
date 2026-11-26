// The title screen and the loading screen (night of 2026-11-22, helper "first"). Engine styling only: panels, lines,
// type, the backdrop blur. The live world is behind the title screen, the camera drifting over the map's best place
// (WbWarmup.cpp); the loading screen covers the warm-up.
#include "Ui/WbHud.h"
#include "WbGame.h"
#include "WbChain.h"
#include "WbWarmup.h"
#include "WbCommon.h"
#include "Engine/Texture2D.h"
#include "Misc/Paths.h"

namespace
{
}

void FWbHud::Title()
{
	// 2a: one ivory card at the left over the live world (the demo railway behind it): the name, a short teal rule, the
	// choices as rows with their symbol and key.
	const FWbLook& L = D.L;
	Panes.Add(FWbRect(0, 0, W, H));
	// title-demo: the soft fade between two far places of the demo railway (paper over the world, under the card)
	AWbWarmup* Wu = Game->GetWarmup();
	const bool bDemo = Game->IsDemo() && !Game->InGame();
	if (Wu && Wu->TitleFade() > 0.001f) { D.Fill(FWbRect(0, 0, W, H), L.CardSolid.WithA(Wu->TitleFade())); }
	struct FB { const TCHAR* Id; const TCHAR* Label; const TCHAR* Key; const TCHAR* Icon; };
	const FB Bs[] = { { TEXT("menu_continue"), Game->InGame() ? TEXT("Continue") : TEXT("Play"), Game->InGame() ? TEXT("Esc") : TEXT("Enter"), TEXT("play") },
		{ TEXT("menu_newmap"), TEXT("New map"), TEXT("Ctrl+N"), TEXT("new_map") },
		{ TEXT("menu_settings"), TEXT("Settings"), TEXT("F10"), TEXT("settings") }, { TEXT("menu_quit"), TEXT("Quit"), TEXT(""), TEXT("power") } };
	// title-demo: over the demo railway, a new map stays the first choice; the railway behind can be explored
	const FB Bd[] = { { TEXT("menu_newmap"), TEXT("New map"), TEXT("Enter"), TEXT("new_map") }, { TEXT("menu_explore"), TEXT("Explore this railway"), TEXT("E"), TEXT("eye") },
		{ TEXT("menu_settings"), TEXT("Settings"), TEXT("F10"), TEXT("settings") }, { TEXT("menu_quit"), TEXT("Quit"), TEXT(""), TEXT("power") } };
	// 2b: with a saved game the title's first choice is Continue (game-age's save_continue: the newest save) and the
	// saves can be opened (ui-age's menu_load); in play (Esc) the menu also saves into a chosen slot (ui-age's
	// saves_save). Without a save the title is as it was.
	const bool bPlay = Game->InGame();
	const bool bSaves = !bPlay && Game->Chain().CanContinue();
	TArray<FB> Rows;
	if (bSaves) { Rows.Add({ TEXT("save_continue"), TEXT("Continue"), TEXT(""), TEXT("play") }); }     // Enter (no key chip: the save's picture stands there)
	for (int32 i = 0; i < int32(UE_ARRAY_COUNT(Bs)); ++i)
	{
		FB B = bDemo ? Bd[i] : Bs[i];
		if (bSaves && i == 0) { B.Key = TEXT(""); }     // Enter is Continue's
		Rows.Add(B);
		if (bPlay && i == 0)
		{
			Rows.Add({ TEXT("saves_save"), TEXT("Save"), TEXT("Ctrl+Shift+S"), TEXT("save") });
			Rows.Add({ TEXT("menu_load"), TEXT("Load"), TEXT(""), TEXT("layers") });
		}
		// 3b (the blind tester): Load whenever the load screen shows anything, and it always shows the game's two ready
		// saves: a newcomer with no save of his own reached them only through Esc in a running game
		if (!bPlay && i == 1) { Rows.Add({ TEXT("menu_load"), TEXT("Load"), TEXT(""), TEXT("layers") }); }
	}
	const int32 Nb = Rows.Num();
	const int32 Rule = Nb - 1;     // the thin rule stands before Quit
	const float Cw = 360.0f, Rh = 40.0f;
	const float Ch = 34.0f + 48.0f + 20.0f + 18.0f + 14.0f + Nb * (Rh + 4.0f) + 12.0f + 24.0f;     // 3b: 12 less (no step line)
	const FWbRect C(56.0f, FMath::RoundToFloat(FMath::Max(60.0f, H * 0.42f - Ch * 0.5f)), Cw, Ch);
	// ui-alive: the card arrives from the left; its rows lift under the pointer
	D.BeginArrive(WbKey(TEXT("title")), C, EWbArrive::FromLeft);
	D.Card(C, -1.0f, true);
	const float X = C.X + 28.0f, Iw = Cw - 56.0f;
	float Y = C.Y + 30.0f;
	D.TextBox(X - 1.0f, Y, 48.0f, TEXT("Freightbound"), GWbTicket ? FWbFont::Tight(36.0f, 0.0f, 600).Caps(0.05f) : FWbFont::W(600, 36.0f, -0.01f), L.Ink);     // ticket: printed capitals
	Y += 56.0f;
	D.Fill(FWbRect(X, Y, 32.0f * D.M.From(WbKey(TEXT("title_rule")), 0.0f, 1.0f, 90.0f), 2.0f), L.Accent, GWbTicket ? 0.0f : 1.0f);     // ui-alive: the rule draws itself
	Y += 12.0f;
	Y += 22.0f;     // 3b: no step line under the name (the title names no step)
	for (int32 i = 0; i < Nb; ++i)
	{
		const FB& B = Rows[i];
		if (i == Rule) { Y += 8.0f; D.Leader(X, X + Iw, Y - 6.0f); }     // ticket: a dotted rule
		const FWbRect Br(X - 10.0f, Y, Iw + 20.0f, Rh);
		const bool bFirst = i == 0;
		const EWbLook St = Hit(FName(B.Id), Br);
		D.BeginControl(Br);
		const float Hv = D.M.To(WbKey(TEXT("title_row"), i), St == EWbLook::Hover || St == EWbLook::Pressed ? 1.0f : 0.0f, 30.0f);
		if (Hv > 0.0f) { D.PushXf(FVector2f(0.0f, 0.0f), 1.0f, FVector2f(0.0f, 0.0f), Hv); D.Well(Br, St); D.PopXf(); }
		const FWbCol Ink = bFirst ? L.Accent : L.Ink;
		D.Icon(FName(B.Icon), Br.X + 10.0f, Br.Y + (Rh - 18.0f) * 0.5f, 18.0f, bFirst ? L.Accent : L.Ink2);
		D.TextBox(Br.X + 40.0f, Br.Y, Rh, B.Label, FWbFont::W(bFirst ? 600 : 500, 15.0f), Ink);
		if (*B.Key)
		{
			const float Kw = FMath::Max(22.0f, D.TextW(B.Key, L.Key()) + 10.0f);
			const FWbRect K(Br.R() - 10.0f - Kw, Br.Y + (Rh - 20.0f) * 0.5f, Kw, 20.0f);
			if (GWbTicket) { D.Stroke(K, L.Rule.WithA(0.42f), 0.0f, 1.0f); }     // ticket: the key in a small printed box
			else { D.Fill(K, L.Trough, 3.0f); }
			D.TextBox(K.X, K.Y, K.H, B.Key, L.Key(), L.Ink2, K.W, 0.5f);
		}
		else if (bSaves && i == 0)
		{
			// Continue shows what it continues, without a word: the save's picture of the map, small, and the hours played
			if (const FWbSaveSlot* Sv = Game->Chain().LatestSave())
			{
				float Rx = Br.R() - 10.0f;
				if (Sv->Hours >= 0.05)
				{
					const FString Hrs = FString::Printf(TEXT("%.1f h"), Sv->Hours);
					Rx -= D.TextW(Hrs, L.Number(11.5f));
					D.TextBox(Rx, Br.Y, Rh, Hrs, L.Number(11.5f), L.Ink2);
					Rx -= 8.0f;
				}
				if (UTexture2D* Pic = Game->Chain().SavePicture(Sv->Id))
				{
					const float Ph = Rh - 10.0f, Pw = Ph * 1.6f;
					const FWbRect Pr(Rx - Pw, Br.Y + 5.0f, Pw, Ph);
					D.Image(Pic, Pr, FWbCol(1, 1, 1, 1), FBox2f(FVector2f(0, 0), FVector2f(1, 1)), GWbTicket ? FVector4f(0, 0, 0, 0) : FVector4f(3, 3, 3, 3), true);
					D.Stroke(Pr, L.Edge, GWbTicket ? 0.0f : 3.0f, 1.0f);
				}
			}
		}
		D.EndControl();
		Y += Rh + 4.0f;
	}
	D.EndArrive();
	// title-demo: what is behind, in one quiet line under the card
	if (bDemo && Wu)
	{
		const FString Cap = Wu->TitleCaption();
		if (!Cap.IsEmpty())
		{
			const FString Line = Cap;
			const FWbFont Ft = L.Name(12.5f);
			const float Tw = D.TextW(Line, Ft) + 44.0f;
			const FWbRect R(C.X, H - 56.0f - 34.0f, Tw, 34.0f);
			D.BeginArrive(WbKey(TEXT("title_cap"), int64(GetTypeHash(Cap))), R, EWbArrive::Rise);     // ui-alive: each place's line arrives
			D.Card(R);
			D.Icon(FName(TEXT("eye")), R.X + 12.0f, R.Y + 9.0f, 16.0f, L.Ink2);
			D.TextBox(R.X + 34.0f, R.Y, R.H, Line, Ft, L.Ink2);
			D.EndArrive();
		}
	}
}

void FWbHud::Loading()
{
	const FWbLook& L = D.L;
	const FWbCol Paper = L.CardSolid.WithA(1.0f), Rule = L.Divider, Ink1 = L.Ink, Ink2 = L.Ink2, Ink3 = L.Ink3, Teal = L.Accent;
	AWbWarmup* Wu = Game->GetWarmup();
	if (!Wu || Wu->LoadingAlpha() <= 0.001f) { return; }
	const float A = Wu->LoadingAlpha();
	Panes.Add(FWbRect(0, 0, W, H));
	D.Fill(FWbRect(0, 0, W, H), Paper.MulA(A));
	// Our own target picture, softly behind (cover-fit, a light veil), and a calm band of paper across the middle.
	const float Cy = H * 0.44f;
	if (UTexture2D* Pic = Wu->Picture())
	{
		const float Pa = float(Pic->GetSizeX()) / FMath::Max(1, Pic->GetSizeY()), Sa = W / FMath::Max(1.0f, H);
		FBox2f Uv(FVector2f(0, 0), FVector2f(1, 1));
		if (Sa > Pa) { const float V = Pa / Sa; Uv = FBox2f(FVector2f(0, 0.5f - V * 0.5f), FVector2f(1, 0.5f + V * 0.5f)); }
		else { const float U = Sa / Pa; Uv = FBox2f(FVector2f(0.5f - U * 0.5f, 0), FVector2f(0.5f + U * 0.5f, 1)); }
		D.Image(Pic, FWbRect(0, 0, W, H), FWbCol(1, 1, 1, A), Uv, FVector4f(0, 0, 0, 0), true);
		D.Fill(FWbRect(0, 0, W, H), Paper.MulA(0.30f * A));
		D.Fill(FWbRect(0, Cy - 92.0f, W, 172.0f), Paper.MulA(0.86f * A));
		D.Fill(FWbRect(0, Cy - 92.0f, W, 1.0f), Rule.MulA(A));
		D.Fill(FWbRect(0, Cy + 80.0f, W, 1.0f), Rule.MulA(A));
	}
	D.TextBox(0.0f, Cy - 58.0f, 46.0f, TEXT("Freightbound"), GWbTicket ? FWbFont::Tight(34.0f, 0.0f, 600).Caps(0.05f) : FWbFont::W(600, 34.0f, -0.01f), Ink1.MulA(A), W, 0.5f);
	const float Lw = 320.0f;
	const FWbRect Line((W - Lw) * 0.5f, Cy + 8.0f, Lw, 2.0f);
	D.Fill(Line, Rule.MulA(A), 1.0f);
	const float Prog = FMath::Clamp(Wu->ShownProgress(), 0.0f, 1.0f);
	D.Fill(FWbRect(Line.X, Line.Y, Lw * Prog, Line.H), Teal.MulA(A), 1.0f);
	// ui-alive: the first engine rides the line it draws (its side picture, running right), so the wait has a little
	// life and shows where it is without a number
	{
		const FName Eng(TEXT("side_veh_tank_engine"));
		if (FWbUiPictures::Get().Has(Eng))
		{
			const float Eh = 24.0f, Ew = Eh * FWbDraw::PictureAspect(Eng);
			const float Head = Line.X + Lw * Prog;
			D.Picture(Eng, FWbRect(FMath::RoundToFloat(Head - Ew * 0.92f), Line.Y - Eh + 3.0f, Ew, Eh), FWbCol(1.0f, 1.0f, 1.0f, A), false, true);
		}
	}
	D.TextBox(0.0f, Cy + 22.0f, 18.0f, Wu->StatusLine(), FWbFont::W(500, 12.0f), Ink2.MulA(A), W, 0.5f);
}
