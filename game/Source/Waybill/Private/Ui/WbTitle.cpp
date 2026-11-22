// The title screen and the loading screen (night of 2026-11-22, helper "first"). Engine styling only: panels, lines,
// type, the backdrop blur. The live world is behind the title screen, the camera drifting over the map's best place
// (WbWarmup.cpp); the loading screen covers the warm-up.
#include "Ui/WbHud.h"
#include "WbGame.h"
#include "WbWarmup.h"
#include "WbCommon.h"
#include "Engine/Texture2D.h"
#include "Misc/Paths.h"

namespace
{
	const FWbCol Paper = FWbCol::Hex(0xF3F0E8);
	const FWbCol PaneT = FWbCol::Hex(0xF5F2EB, 0.84f);
	const FWbCol Ink1 = FWbCol::Hex(0x22262B);
	const FWbCol Ink2 = FWbCol::Hex(0x5A6068);
	const FWbCol Ink3 = FWbCol::Hex(0x8A9098);
	const FWbCol Rule = FWbCol(0.0f, 0.0f, 0.0f, 0.11f);
	const FWbCol Hover = FWbCol(0.0f, 0.0f, 0.0f, 0.055f);
	const FWbCol Press = FWbCol(0.0f, 0.0f, 0.0f, 0.11f);
	const FWbCol Teal = FWbCol::Hex(0x1E6E6A);

	const TCHAR* StepLine = TEXT("Working title · step 1c: signals");
}

void FWbHud::Title()
{
	// A slim column on the left over the live world: the name, a short rule, the choices with their keys.
	Panes.Add(FWbRect(0, 0, W, H));
	// title-demo: the soft fade between two far places of the demo railway (paper over the world, under the column)
	AWbWarmup* Wu = Game->GetWarmup();
	const bool bDemo = Game->IsDemo() && !Game->InGame();
	if (Wu && Wu->TitleFade() > 0.001f) { D.Fill(FWbRect(0, 0, W, H), Paper.MulA(Wu->TitleFade())); }
	const float Cw = FMath::Clamp(W * 0.22f, 340.0f, 420.0f);
	const FWbRect Col(0.0f, 0.0f, Cw, H);
	D.Blur(Col, 0.0f, 14.0f);
	D.Fill(Col, PaneT);
	D.Fill(FWbRect(Col.R() - 1.0f, 0.0f, 1.0f, H), Rule);
	const float X = 48.0f, Iw = Cw - 2.0f * X + 16.0f;
	float Y = FMath::Max(80.0f, H * 0.30f);
	D.TextBox(X - 2.0f, Y, 52.0f, TEXT("Freightbound"), FWbFont::W(600, 40.0f, -0.01f), Ink1);
	Y += 60.0f;
	D.Fill(FWbRect(X, Y, 36.0f, 2.0f), Teal);
	Y += 14.0f;
	D.TextBox(X, Y, 16.0f, StepLine, FWbFont::W(400, 11.0f), Ink3);
	Y += 52.0f;
	struct FB { const TCHAR* Id; const TCHAR* Label; const TCHAR* Key; };
	const FB Bs[] = { { TEXT("menu_continue"), Game->InGame() ? TEXT("Continue") : TEXT("Play"), Game->InGame() ? TEXT("Esc") : TEXT("Enter") }, { TEXT("menu_newmap"), TEXT("New map"), TEXT("Ctrl+N") },
		{ TEXT("menu_settings"), TEXT("Settings"), TEXT("F10") }, { TEXT("menu_quit"), TEXT("Quit"), TEXT("") } };
	// title-demo: over the demo railway, a new map stays the first choice; the railway behind can be explored
	const FB Bd[] = { { TEXT("menu_newmap"), TEXT("New map"), TEXT("Enter") }, { TEXT("menu_explore"), TEXT("Explore this railway"), TEXT("E") },
		{ TEXT("menu_settings"), TEXT("Settings"), TEXT("F10") }, { TEXT("menu_quit"), TEXT("Quit"), TEXT("") } };
	const int32 Nb = UE_ARRAY_COUNT(Bs);
	for (int32 i = 0; i < Nb; ++i)
	{
		const FB& B = bDemo ? Bd[i] : Bs[i];
		if (i == 3) { Y += 10.0f; D.Fill(FWbRect(X, Y - 6.0f, Iw - 16.0f, 1.0f), Rule); }
		const FWbRect Br(X - 12.0f, Y, Iw, 38.0f);
		Ctls.Add({ FName(B.Id), Br });
		const bool bHover = Br.Contains(MouseRef);
		const bool bFirst = i == 0;
		D.Fill(Br, bHover ? (Pressed == FName(B.Id) ? Press : Hover) : FWbCol(0, 0, 0, 0), 4.0f);
		if (bFirst) { D.Fill(FWbRect(Br.X, Br.Y + 9.0f, 2.0f, 20.0f), Teal, 1.0f); }
		D.TextBox(Br.X + 12.0f, Br.Y, Br.H, B.Label, FWbFont::W(bFirst ? 600 : 500, 15.0f), bFirst ? Teal : Ink1);
		if (*B.Key) { D.TextBox(Br.X, Br.Y, Br.H, B.Key, FWbFont::Tight(11.0f), Ink3, Br.W - 12.0f, 1.0f); }
		Y += 40.0f;
	}
	// title-demo: what is behind, in one quiet line at the column's foot
	if (bDemo && Wu)
	{
		const FString Cap = Wu->TitleCaption();
		if (!Cap.IsEmpty())
		{
			const float Cy = H - 72.0f;
			D.Fill(FWbRect(X, Cy - 10.0f, 18.0f, 1.0f), Rule);
			D.TextBox(X, Cy, 16.0f, TEXT("The railway behind"), FWbFont::W(500, 10.5f), Ink3);
			D.TextBox(X, Cy + 18.0f, 18.0f, Cap, FWbFont::W(500, 12.5f), Ink2);
		}
	}
}

void FWbHud::Loading()
{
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
	D.TextBox(0.0f, Cy - 58.0f, 46.0f, TEXT("Freightbound"), FWbFont::W(600, 34.0f, -0.01f), Ink1.MulA(A), W, 0.5f);
	const float Lw = 320.0f;
	const FWbRect Line((W - Lw) * 0.5f, Cy + 8.0f, Lw, 2.0f);
	D.Fill(Line, Rule.MulA(A), 1.0f);
	D.Fill(FWbRect(Line.X, Line.Y, Lw * FMath::Clamp(Wu->ShownProgress(), 0.0f, 1.0f), Line.H), Teal.MulA(A), 1.0f);
	D.TextBox(0.0f, Cy + 22.0f, 18.0f, Wu->StatusLine(), FWbFont::W(500, 12.0f), Ink2.MulA(A), W, 0.5f);
	D.TextBox(0.0f, Cy + 52.0f, 16.0f, StepLine, FWbFont::W(400, 10.5f), Ink3.MulA(A), W, 0.5f);
}

float FWbHud::BookExample(float X, float Y, float Wd, const FString& Page)
{
	// title-demo: the handbook's signal pages show their rule working on the demo railway. On another map the first
	// click arms it (the map in play would be left) and says so; a second click goes.
	const int32 Place = AWbWarmup::ExamplePlaceFor(Page);
	static int32 bHaveDemo = -1;
	if (bHaveDemo < 0) { bHaveDemo = FPaths::FileExists(Wb::DataDir() / TEXT("demo.wbsave")) ? 1 : 0; }
	if (Place < 0 || (!bHaveDemo && !Game->IsDemo())) { return Y; }
	const FName Id(*FString::Printf(TEXT("hb_example_%d"), Place));
	const bool bArmed = !Game->IsDemo() && Game->ExampleArmed(Place);
	const FWbRect Br(X, Y + 2.0f, Wd, 26.0f);
	Ctls.Add({ Id, Br });
	const bool bHover = Br.Contains(MouseRef);
	D.Fill(Br, bHover ? (Pressed == Id ? Press : Hover) : FWbCol(0, 0, 0, 0.0f), 3.0f);
	D.Stroke(Br, Teal.MulA(0.55f), 3.0f);
	const TCHAR* Label = bArmed ? TEXT("Click again: this map is left for the demo railway") : TEXT("Show me a working example");
	D.TextBox(Br.X + 10.0f, Br.Y, Br.H, Label, FWbFont::W(600, 11.0f), Teal);
	return Br.B() + 8.0f;
}
