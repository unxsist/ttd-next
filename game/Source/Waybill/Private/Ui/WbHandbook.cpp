// Step 1c (the notes of step 1c-signals sections 2 and 4): the handbook, a docked panel on the left that F1 opens, and
// the cards at the bottom left (hints when trains block each other, news of a crash) with their markers in the world.
// The handbook's pages are game/Content/Ui/Lang/nl_handbook.txt (English and Dutch in one file: it is a language file
// too); their pictures are stills from the game camera (game/Content/Ui/Handbook/*.jpg, made by
// tools/game/scripts/handbook_pics.txt), never drawn in code. Paragraphs are translated whole, then wrapped.
#include "Ui/WbHud.h"
#include "Ui/WbUiLang.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbSignals.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	// the light theme (as WbHud.cpp)
	const FWbCol Pane = FWbCol::Hex(0xF4F1EA, 0.95f);
	const FWbCol PaneSolid = FWbCol::Hex(0xF7F5F0, 0.98f);
	const FWbCol Text1 = FWbCol::Hex(0x22262B);
	const FWbCol Text2 = FWbCol::Hex(0x5A6068);
	const FWbCol Text3 = FWbCol::Hex(0x8A9098);
	const FWbCol LineC = FWbCol(0.0f, 0.0f, 0.0f, 0.11f);
	const FWbCol HoverC = FWbCol(0.0f, 0.0f, 0.0f, 0.055f);
	const FWbCol PressC = FWbCol(0.0f, 0.0f, 0.0f, 0.11f);
	const FWbCol Accent = FWbCol::Hex(0x1E6E6A);
	const FWbCol AccentWash = FWbCol::Hex(0x1E6E6A, 0.12f);
	const FWbCol Warn = FWbCol::Hex(0xB0450E);
	const FWbShadowLayer Shadow{ 0.0f, 2.0f, 10.0f, FWbCol(0.0f, 0.0f, 0.0f, 0.16f) };
	FWbFont F(int32 Weight, float Size) { return FWbFont::W(Weight, Size); }
	const float BookW = 392.0f, Pad = 14.0f;
	const float CardW = 340.0f;
}

// ------------------------------------------------------------------------------------------------ text

float FWbHud::Para(float X, float Y, float Wd, const FString& English, const FWbFont& Ft, const FWbCol& C, float LineH)
{
	const FString S = WbT(English);
	TArray<FString> Words;
	S.ParseIntoArray(Words, TEXT(" "), true);
	// the line is drawn as given: it was translated whole above
	GWbRawText = true;
	FString Line;
	auto Emit = [&]() { if (!Line.IsEmpty()) { D.TextBox(X, Y, LineH, Line, Ft, C); Y += LineH; Line.Reset(); } };
	for (const FString& Wd0 : Words)
	{
		const FString Try = Line.IsEmpty() ? Wd0 : Line + TEXT(" ") + Wd0;
		if (!Line.IsEmpty() && D.TextW(Try, Ft) > Wd) { Emit(); Line = Wd0; }
		else { Line = Try; }
	}
	Emit();
	GWbRawText = false;
	return Y;
}

// ------------------------------------------------------------------------------------------------ the handbook

void FWbHud::LoadBook()
{
	bBookLoaded = true;
	Pages.Reset();
	FString Text;
	const FString Path = FWbUiTheme::Dir() / TEXT("Lang") / TEXT("nl_handbook.txt");
	if (!FFileHelper::LoadFileToString(Text, *Path)) { UE_LOG(LogWb, Warning, TEXT("LogWb: handbook: cannot read %s"), *Path); return; }
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines, false);
	FString Section;
	bool bSectionName = false;      // the next en: names the section
	bool bTitle = false;            // the next en: is the page's title
	for (const FString& Raw : Lines)
	{
		const FString L = Raw.TrimStartAndEnd();
		if (L.StartsWith(TEXT("#")) || L.IsEmpty()) { continue; }
		if (L == TEXT("section")) { bSectionName = true; continue; }
		if (L.StartsWith(TEXT("page ")))
		{
			FBookPage& P = Pages.AddDefaulted_GetRef();
			P.Id = L.Mid(5).TrimStartAndEnd();
			P.Section = Section;
			bTitle = true;
			continue;
		}
		if (L.StartsWith(TEXT("pic:")) && Pages.Num()) { Pages.Last().Pic = L.Mid(4).TrimStartAndEnd(); continue; }
		if (!L.StartsWith(TEXT("en:"))) { continue; }
		const FString En = L.Mid(3).TrimStartAndEnd();
		if (bSectionName) { Section = En; bSectionName = false; continue; }
		if (!Pages.Num()) { continue; }
		if (bTitle) { Pages.Last().Title = En; bTitle = false; continue; }
		Pages.Last().Paras.Add(En);
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: handbook: %d pages"), Pages.Num());
}

void FWbHud::OpenBook(const FString& Page)
{
	if (!bBookLoaded) { LoadBook(); }
	bBook = true;
	BookAt = -1;
	for (int32 i = 0; i < Pages.Num(); ++i) { if (Pages[i].Id == Page) { BookAt = i; } }
}

void FWbHud::BookAction(const FString& Id)
{
	if (!bBookLoaded) { LoadBook(); }
	if (Id == TEXT("handbook")) { if (bBook) { bBook = false; } else { OpenBook(BookPageId()); } }
	else if (Id == TEXT("handbook_signals")) { if (bBook && BookPageId() == TEXT("which")) { bBook = false; } else { OpenBook(TEXT("which")); } }
	else if (Id == TEXT("hb_close")) { bBook = false; }
	else if (Id == TEXT("hb_contents")) { BookAt = -1; }
	else if (Id == TEXT("hb_prev")) { BookAt = BookAt <= 0 ? -1 : BookAt - 1; }
	else if (Id == TEXT("hb_next")) { BookAt = FMath::Min(BookAt + 1, Pages.Num() - 1); }
	else if (Id.StartsWith(TEXT("hb_page_"))) { OpenBook(Id.RightChop(8)); }
}

void FWbHud::Handbook()
{
	if (!bBook) { return; }
	if (!bBookLoaded) { LoadBook(); }
	const FWbRect R(8.0f, BarBottom + 8.0f, BookW, 0.0f);
	const int32 At = D.Hole(2);
	float Y = R.Y;
	const float X = R.X + Pad, Wd = R.W - 2 * Pad;
	auto SmallButton = [&](FName Id, const FWbRect& Br, FName Icon, const FString& Label, const TCHAR* Key)
	{
		Ctls.Add({ Id, Br });
		const bool bHover = Br.Contains(MouseRef);
		D.Fill(Br, bHover ? (Pressed == Id ? PressC : HoverC) : FWbCol(0, 0, 0, 0.035f), 3.0f);
		D.Stroke(Br, LineC, 3.0f);
		const FWbFont Ft = F(500, 11.0f);
		const float Tw = D.TextW(Label, Ft) + (Icon.IsNone() ? 0.0f : 17.0f);
		float Tx = Br.X + (Br.W - Tw) * 0.5f;
		if (!Icon.IsNone()) { D.Icon(Icon, Tx, Br.Y + 5.0f, 13.0f, Text1); Tx += 17.0f; }
		D.TextBox(Tx, Br.Y, Br.H, Label, Ft, Text1);
		if (bHover && Key)
		{
			if (HoverId != Id) { HoverId = Id; HoverSince = Now; }
			HoverTip = { Label, Key, TEXT("") }; HoverRect = Br; bHoverTip = true;
		}
	};
	// header: the book's name or the page's title, and close
	const bool bContents = !Pages.IsValidIndex(BookAt);
	D.Icon(FName(TEXT("info")), X, Y + 12.0f, 16.0f, Text1);
	D.TextBox(X + 24.0f, Y + 8.0f, 22.0f, bContents ? FString(TEXT("Handbook")) : Pages[BookAt].Title, F(600, 14.0f), Text1);
	if (!bContents) { D.TextBox(X + 24.0f, Y + 30.0f, 16.0f, Pages[BookAt].Section, F(500, 11.0f), Text3); }
	{
		const FWbRect Cr(R.R() - 30.0f, Y + 9.0f, 20.0f, 20.0f);
		Ctls.Add({ FName(TEXT("hb_close")), Cr });
		if (Cr.Contains(MouseRef))
		{
			D.Fill(Cr, HoverC, 3.0f);
			if (HoverId != FName(TEXT("hb_close"))) { HoverId = TEXT("hb_close"); HoverSince = Now; }
			HoverTip = { TEXT("Close"), TEXT("F1"), TEXT("") }; HoverRect = Cr; bHoverTip = true;
		}
		D.Icon(FName(TEXT("close")), Cr.X + 3.0f, Cr.Y + 3.0f, 14.0f, Text2);
	}
	Y += bContents ? 34.0f : 50.0f;
	D.Fill(FWbRect(X, Y - 1.0f, Wd, 1.0f), LineC);
	Y += 8.0f;
	if (bContents)
	{
		D.TextBox(X, Y, 16.0f, TEXT("Short pages with a picture each. F1 opens and closes the handbook."), F(400, 11.0f), Text2);
		Y += 22.0f;
		FString Sec = TEXT("\x01");
		for (int32 i = 0; i < Pages.Num(); ++i)
		{
			if (Pages[i].Section != Sec)
			{
				Sec = Pages[i].Section;
				Y += 4.0f;
				D.TextBox(X, Y, 18.0f, Sec, F(600, 12.0f), Text1);
				Y += 20.0f;
			}
			const FName Id(*(TEXT("hb_page_") + Pages[i].Id));
			const FWbRect Rr(X - 4.0f, Y, Wd + 8.0f, 22.0f);
			Ctls.Add({ Id, Rr });
			if (Rr.Contains(MouseRef)) { D.Fill(Rr, Pressed == Id ? PressC : HoverC, 3.0f); }
			D.Icon(FName(TEXT("chevron_right")), X + 2.0f, Y + 5.0f, 12.0f, Text3);
			D.TextBox(X + 20.0f, Y, 22.0f, Pages[i].Title, F(500, 11.5f), Text1);
			Y += 22.0f;
		}
		if (Game->Settings().bStepsOff)
		{
			const FName Id(TEXT("steps_on"));
			const FWbRect Rr(X - 4.0f, Y + 4.0f, Wd + 8.0f, 22.0f);
			Ctls.Add({ Id, Rr });
			if (Rr.Contains(MouseRef)) { D.Fill(Rr, Pressed == Id ? PressC : HoverC, 3.0f); }
			D.Icon(FName(TEXT("flag")), X + 2.0f, Rr.Y + 5.0f, 12.0f, Accent);
			D.TextBox(X + 20.0f, Rr.Y, 22.0f, TEXT("Show First steps again"), F(500, 11.5f), Accent);
			Y += 28.0f;
		}
		Y += 6.0f;
	}
	else
	{
		const FBookPage& P = Pages[BookAt];
		// the picture: a still from the game camera, 16:9 across the panel
		if (!P.Pic.IsEmpty())
		{
			TStrongObjectPtr<UTexture2D>* Tex = BookPics.Find(P.Pic);
			if (!Tex)
			{
				UTexture2D* T = FImageUtils::ImportFileAsTexture2D(FWbUiTheme::Dir() / TEXT("Handbook") / (P.Pic + TEXT(".jpg")));
				if (!T) { UE_LOG(LogWb, Display, TEXT("LogWb: handbook: no picture %s yet"), *P.Pic); }
				Tex = &BookPics.Add(P.Pic, TStrongObjectPtr<UTexture2D>(T));
			}
			if (Tex->IsValid())
			{
				UTexture2D* T = Tex->Get();
				const float Ph = Wd * T->GetSizeY() / FMath::Max(1, T->GetSizeX());
				const FWbRect Pr(X, Y, Wd, Ph);
				D.Image(T, Pr, FWbCol(1, 1, 1, 1), FBox2f(FVector2f(0, 0), FVector2f(1, 1)), FVector4f(4, 4, 4, 4), true);
				D.Stroke(Pr, LineC, 4.0f);
				Y += Ph + 10.0f;
			}
		}
		for (const FString& Pa : P.Paras)
		{
			const bool bPoint = Pa.StartsWith(TEXT("- "));
			if (bPoint)
			{
				// a point is translated with its "- " (that is the table's key), then the mark is drawn instead
				FString Tr = WbT(Pa);
				Tr.RemoveFromStart(TEXT("- "));
				D.Fill(FWbRect(X + 4.0f, Y + 7.0f, 4.0f, 4.0f), Accent, 2.0f);
				Y = Para(X + 14.0f, Y, Wd - 14.0f, Tr, F(400, 12.0f), Text1, 18.0f) + 4.0f;
			}
			else { Y = Para(X, Y, Wd, Pa, F(400, 12.0f), Text1, 18.0f) + 7.0f; }
		}
		Y = BookExample(X, Y, Wd, P.Id);     // title-demo: the demo railway at the matching place (Ui/WbTitle.cpp)
		Y += 4.0f;
		const float Bw = (Wd - 8.0f) / 3.0f;
		SmallButton(TEXT("hb_prev"), FWbRect(X, Y, Bw, 24.0f), FName(), TEXT("Back"), nullptr);
		SmallButton(TEXT("hb_contents"), FWbRect(X + Bw + 4.0f, Y, Bw, 24.0f), TEXT("menu"), TEXT("Contents"), nullptr);
		if (BookAt + 1 < Pages.Num()) { SmallButton(TEXT("hb_next"), FWbRect(X + 2 * (Bw + 4.0f), Y, Bw, 24.0f), TEXT("chevron_right"), TEXT("Next"), nullptr); }
		Y += 32.0f;
	}
	const FWbRect Full(R.X, R.Y, R.W, FMath::Max(60.0f, Y - R.Y + 4.0f));
	D.FillHole(At);
	D.Shadow(Full, Shadow, 5.0f);
	D.Fill(Full, Pane, 5.0f);
	D.EndHole();
	Panes.Add(Full);
	BookTop = Full.B();
}

// ------------------------------------------------------------------------------------------------ the cards

float FWbHud::StepsCard(float Bottom)
{
	// "First steps" (round 3): a calm card at the bottom of the hint area; folds to one line, closes for good from its
	// own menu, never over the middle of the screen, never stops play.
	AWbSignals* Sg = Game->GetSignals();
	if (!Sg || !Sg->StepsVisible()) { return Bottom; }
	FWbSteps& St = Sg->Steps;
	const float X = 8.0f, Wd = CardW;
	const bool bAll = St.AllDone();
	const int32 N = FMath::Min(St.NumDone(), FWbSteps::Count - 1);
	const FString Progress = FString::Printf(TEXT("%d of %d"), St.NumDone(), FWbSteps::Count);
	const FString Body = bAll ? FString(FWbSteps::Closing()) : FString(FWbSteps::Text(N));
	auto SmallIcon = [&](FName Id, const FWbRect& Br, FName Icon, const TCHAR* Tip)
	{
		Ctls.Add({ Id, Br });
		if (Br.Contains(MouseRef))
		{
			D.Fill(Br, Pressed == Id ? PressC : HoverC, 3.0f);
			if (HoverId != Id) { HoverId = Id; HoverSince = Now; }
			HoverTip = { Tip, TEXT(""), TEXT("") }; HoverRect = Br; bHoverTip = true;
		}
		D.Icon(Icon, Br.X + 3.0f, Br.Y + 3.0f, 12.0f, Text2);
	};
	if (St.bFolded && !bAll)
	{
		const FWbRect R(X, Bottom - 30.0f, Wd, 30.0f);
		D.Shadow(R, Shadow, 5.0f); D.Fill(R, PaneSolid, 5.0f); Panes.Add(R);
		D.Fill(FWbRect(R.X, R.Y + 6.0f, 3.0f, R.H - 12.0f), Accent, 1.5f);
		D.Icon(FName(TEXT("flag")), R.X + 12.0f, R.Y + 8.0f, 14.0f, Accent);
		const float Tw = D.TextBox(R.X + 34.0f, R.Y, R.H, TEXT("First steps"), F(600, 12.0f), Text1);
		D.TextBox(R.X + 42.0f + Tw, R.Y, R.H, Progress, F(500, 11.0f), Text3);
		SmallIcon(TEXT("steps_fold"), FWbRect(R.R() - 28.0f, R.Y + 6.0f, 18.0f, 18.0f), TEXT("chevron_down"), TEXT("Open"));
		return R.Y - 8.0f;
	}
	// measure the sentence
	const float TxtW = Wd - 36.0f - 12.0f;
	int32 Lines = 1;
	{
		const FString Tr = WbT(Body);
		TArray<FString> Words; Tr.ParseIntoArray(Words, TEXT(" "), true);
		FString Line;
		GWbRawText = true;
		for (const FString& W0 : Words) { const FString Try = Line.IsEmpty() ? W0 : Line + TEXT(" ") + W0; if (!Line.IsEmpty() && D.TextW(Try, F(400, 11.5f)) > TxtW) { ++Lines; Line = W0; } else { Line = Try; } }
		GWbRawText = false;
	}
	const float Ch = 32.0f + Lines * 17.0f + (bAll ? 8.0f : 34.0f) + (St.bMenu ? 30.0f : 0.0f);
	const FWbRect R(X, Bottom - Ch, Wd, Ch);
	D.Shadow(R, Shadow, 5.0f); D.Fill(R, PaneSolid, 5.0f); Panes.Add(R);
	D.Fill(FWbRect(R.X, R.Y + 6.0f, 3.0f, R.H - 12.0f), Accent, 1.5f);
	D.Icon(FName(TEXT("flag")), R.X + 12.0f, R.Y + 11.0f, 15.0f, Accent);
	const float Tw = D.TextBox(R.X + 36.0f, R.Y + 8.0f, 20.0f, TEXT("First steps"), F(600, 12.0f), Text1);
	D.TextBox(R.X + 44.0f + Tw, R.Y + 8.0f, 20.0f, Progress, F(500, 11.0f), Text3);
	// a bar of seven small marks: done ones filled
	for (int32 i = 0; i < FWbSteps::Count; ++i)
	{
		const FWbRect M(R.R() - 64.0f - 92.0f + i * 13.0f, R.Y + 15.0f, 10.0f, 4.0f);
		D.Fill(M, i < St.NumDone() ? Accent : LineC, 2.0f);
	}
	if (!bAll)
	{
		SmallIcon(TEXT("steps_menu"), FWbRect(R.R() - 50.0f, R.Y + 9.0f, 18.0f, 18.0f), TEXT("more"), TEXT("More"));
		SmallIcon(TEXT("steps_fold"), FWbRect(R.R() - 28.0f, R.Y + 9.0f, 18.0f, 18.0f), TEXT("minus"), TEXT("Fold"));
	}
	float Y = Para(R.X + 36.0f, R.Y + 32.0f, TxtW, Body, F(400, 11.5f), Text2, 17.0f);
	auto Btn = [&](FName Id, float Bx, float By, const TCHAR* Label)
	{
		const float Bw = D.TextW(Label, F(600, 11.0f)) + 20.0f;
		const FWbRect Br(Bx, By, Bw, 22.0f);
		Ctls.Add({ Id, Br });
		const bool bHover = Br.Contains(MouseRef);
		D.Fill(Br, bHover ? (Pressed == Id ? PressC : AccentWash) : FWbCol(0, 0, 0, 0.035f), 3.0f);
		D.Stroke(Br, bHover ? Accent.WithA(0.55f) : LineC, 3.0f);
		D.TextBox(Br.X, Br.Y, Br.H, Label, F(600, 11.0f), bHover ? Accent : Text1, Br.W, 0.5f);
		return Bw;
	};
	if (!bAll) { Btn(TEXT("steps_how"), R.X + 36.0f, Y + 5.0f, TEXT("How?")); Y += 30.0f; }
	if (St.bMenu) { Btn(TEXT("steps_off"), R.X + 36.0f, Y + 3.0f, TEXT("Hide First steps for good")); }
	return R.Y - 8.0f;
}

void FWbHud::CardsDraw()
{
	float Bottom = StepsCard(H - 22.0f - 10.0f);      // over the hint line
	if (Cards.Num() == 0) { return; }
	const float X = 8.0f;
	int32 Shown = 0;
	for (const FWbCard& Cd : Cards)
	{
		if (Shown >= 3) { break; }
		// measure: title, the text wrapped, the buttons
		const float Wd = CardW - 2 * 12.0f - 24.0f;
		const FString Body = WbT(Cd.Text);
		TArray<FString> Words;
		Body.ParseIntoArray(Words, TEXT(" "), true);
		int32 NLines = Body.IsEmpty() ? 0 : 1;
		{
			FString Line;
			for (const FString& W0 : Words)
			{
				const FString Try = Line.IsEmpty() ? W0 : Line + TEXT(" ") + W0;
				GWbRawText = true;
				const float Tw = D.TextW(Try, F(400, 11.5f));
				GWbRawText = false;
				if (!Line.IsEmpty() && Tw > Wd) { ++NLines; Line = W0; } else { Line = Try; }
			}
		}
		const float Ch = 12.0f + 18.0f + NLines * 17.0f + (Cd.Buttons.Num() ? 32.0f : 6.0f) + 4.0f;
		const FWbRect R(X, Bottom - Ch, CardW, Ch);
		if (R.Y < BookTop + 8.0f && bBook) { break; }     // never over the handbook
		const float Fade = FMath::Clamp(float(Now - Cd.Born) / 0.25f, 0.0f, 1.0f);
		D.PushXf(FVector2f(-14.0f * (1.0f - Fade), 0.0f), 1.0f, FVector2f(R.X, R.Y), Fade);
		D.Shadow(R, Shadow, 5.0f);
		D.Fill(R, PaneSolid, 5.0f);
		D.Fill(FWbRect(R.X, R.Y + 6.0f, 3.0f, R.H - 12.0f), Cd.bWarn ? Warn : Accent, 1.5f);
		Panes.Add(R);
		D.Icon(Cd.Icon.IsNone() ? FName(TEXT("hint")) : Cd.Icon, R.X + 12.0f, R.Y + 12.0f, 15.0f, Cd.bWarn ? Warn : Accent);
		D.TextBox(R.X + 36.0f, R.Y + 9.0f, 20.0f, Cd.Title, F(600, 12.0f), Text1);
		// close
		const FName CloseId(*(TEXT("card_close_") + Cd.Key));
		const FWbRect Cr(R.R() - 26.0f, R.Y + 8.0f, 18.0f, 18.0f);
		Ctls.Add({ CloseId, Cr });
		if (Cr.Contains(MouseRef)) { D.Fill(Cr, HoverC, 3.0f); }
		D.Icon(FName(TEXT("close")), Cr.X + 3.0f, Cr.Y + 3.0f, 12.0f, Text3);
		float Y = Para(R.X + 36.0f, R.Y + 30.0f, Wd, Cd.Text, F(400, 11.5f), Text2, 17.0f);
		if (Cd.Buttons.Num())
		{
			float Bx = R.X + 36.0f;
			Y += 5.0f;
			for (const TPair<FName, FString>& B : Cd.Buttons)
			{
				const float Bw = D.TextW(B.Value, F(600, 11.0f)) + 20.0f;
				const FWbRect Br(Bx, Y, Bw, 22.0f);
				Ctls.Add({ B.Key, Br });
				const bool bHover = Br.Contains(MouseRef);
				D.Fill(Br, bHover ? (Pressed == B.Key ? PressC : AccentWash) : FWbCol(0, 0, 0, 0.035f), 3.0f);
				D.Stroke(Br, bHover ? Accent.WithA(0.55f) : LineC, 3.0f);
				D.TextBox(Br.X, Br.Y, Br.H, B.Value, F(600, 11.0f), bHover ? Accent : Text1, Br.W, 0.5f);
				Bx += Bw + 6.0f;
			}
		}
		D.PopXf();
		Bottom = R.Y - 8.0f;
		++Shown;
	}
}

void FWbHud::CardMarkers()
{
	// A small marker in the world where a card points: a ring and a pin, calm, no flashing.
	AWbCameraRig* Rig = Game->GetRig();
	if (!Rig) { return; }
	for (const FWbCard& Cd : Cards)
	{
		if (!Cd.bHasWorld) { continue; }
		FVector2f P;
		if (!Rig->Project(Cd.World + FVector(0, 0, 700.0), P)) { continue; }
		FVector2f G;
		if (!Rig->Project(Cd.World, G)) { continue; }
		P /= Scale; G /= Scale;
		const FWbCol Ink = Cd.bWarn ? Warn : Accent;
		const float Pulse = 0.5f + 0.5f * FMath::Sin(float(Now - Cd.Born) * 2.2f);
		D.Lines({ G, P + FVector2f(0.0f, 10.0f) }, FWbCol(0, 0, 0, 0.35f), 2.6f);
		D.Lines({ G, P + FVector2f(0.0f, 10.0f) }, Ink, 1.4f);
		const FWbRect Pin(P.X - 10.0f, P.Y - 10.0f, 20.0f, 20.0f);
		D.Shadow(Pin, FWbShadowLayer{ 0.0f, 1.0f, 4.0f, FWbCol(0, 0, 0, 0.25f) }, 10.0f);
		D.Fill(Pin, PaneSolid, 10.0f);
		D.Stroke(Pin, Ink.WithA(0.6f + 0.4f * Pulse), 10.0f, 1.5f);
		D.Icon(Cd.Icon.IsNone() ? FName(TEXT("hint")) : Cd.Icon, Pin.X + 3.0f, Pin.Y + 3.0f, 14.0f, Ink);
	}
}

// ------------------------------------------------------------------------------------------------ the helper's reasons

void FWbHud::SignalTags()
{
	AWbSignals* Sg = Game->GetSignals();
	AWbCameraRig* Rig = Game->GetRig();
	AWbLand* Land = Game->GetLand();
	if (!Sg || !Rig) { return; }
	// the suggestion's tiles, outlined softly
	if (Land)
	{
		for (const FIntPoint& T : Sg->SuggestArea)
		{
			int32 h[4];
			Land->DrawnCorners(T.X, T.Y, h);
			FVector2f A, B, Cc, E;
			const double L = 0.1;
			if (!Rig->Project(Wb::ToUE(T.X, T.Y, h[0] + L), A) || !Rig->Project(Wb::ToUE(T.X + 1, T.Y, h[1] + L), B) || !Rig->Project(Wb::ToUE(T.X + 1, T.Y + 1, h[3] + L), Cc) || !Rig->Project(Wb::ToUE(T.X, T.Y + 1, h[2] + L), E)) { continue; }
			D.Lines({ A / Scale, B / Scale, Cc / Scale, E / Scale, A / Scale }, FWbCol::Hex(0x4FD1C5, 0.55f), 1.2f);
		}
	}
	// each ghost signal's reason as a small tag over it; tags that would overlap are dropped (the first ones stay)
	TArray<FWbRect> Taken;
	for (const AWbSignals::FReason& R : Sg->Reasons)
	{
		FVector2f P;
		if (!Rig->Project(R.World, P)) { continue; }
		P /= Scale;
		const FWbFont Ft = F(500, 11.0f);
		const float Tw = D.TextW(R.Text, Ft) + 14.0f;
		const FWbRect Rr(P.X - Tw * 0.5f, P.Y - 22.0f, Tw, 19.0f);
		bool bHit = false;
		for (const FWbRect& O : PrevPanes) { if (Rr.X < O.R() && Rr.R() > O.X && Rr.Y < O.B() && Rr.B() > O.Y) { bHit = true; break; } }     // never under a pane
		for (const FWbRect& O : Taken) { if (Rr.X < O.R() && Rr.R() > O.X && Rr.Y < O.B() && Rr.B() > O.Y) { bHit = true; break; } }
		if (bHit) { continue; }
		Taken.Add(Rr);
		D.Shadow(Rr, FWbShadowLayer{ 0.0f, 1.0f, 4.0f, FWbCol(0, 0, 0, 0.22f) }, 3.0f);
		D.Fill(Rr, PaneSolid, 3.0f);
		D.Fill(FWbRect(Rr.X, Rr.Y + 3.0f, 2.0f, Rr.H - 6.0f), Accent, 1.0f);
		D.TextBox(Rr.X, Rr.Y, Rr.H, R.Text, Ft, Text1, Rr.W, 0.5f);
		D.Lines({ FVector2f(P.X, Rr.B()), FVector2f(P.X, P.Y - 1.0f) }, Accent.WithA(0.7f), 1.2f);
	}
}
