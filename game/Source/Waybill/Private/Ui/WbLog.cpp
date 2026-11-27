// s3c: the log panel (the notes of step 3c-after-m16 part A). One small card over the research card, bottom left: the
// lines of FWbChain::Log() as short sentences (Dutch and English through the language table), oldest at the top. An open
// goal has a hollow ring, a done one a tick and paler words, a wait or refusal the oxblood mark of the ticket's stamp.
// A new line carries a plan wash. A line that names a place moves the camera there when clicked; nothing else on the
// screen lights up because of the log.

#include "Ui/WbHud.h"
#include "Ui/WbUiLang.h"
#include "WbChain.h"
#include "WbCamera.h"
#include "WbGame.h"
#include "WbTune.h"

namespace
{
	/** Words of S (already in the language in use) cut into lines no wider than Width. */
	TArray<FString> WbWrap(FWbDraw& D, const FString& S, const FWbFont& F, float Width)
	{
		TArray<FString> Words, Out;
		S.ParseIntoArray(Words, TEXT(" "));
		const bool bWasRaw = GWbRawText;
		GWbRawText = true;     // measured as it is: the pieces of a wrap are not texts of their own (no "untranslated" noise)
		FString Cur;
		for (const FString& W : Words)
		{
			const FString Try = Cur.IsEmpty() ? W : Cur + TEXT(" ") + W;
			if (!Cur.IsEmpty() && D.TextW(Try, F) > Width) { Out.Add(Cur); Cur = W; }
			else { Cur = Try; }
		}
		if (!Cur.IsEmpty()) { Out.Add(Cur); }
		GWbRawText = bWasRaw;
		return Out;
	}

	/** A log line in the language in use. s3c-c: a research goal with its deeds ("Research goal: Coal: 240 / 700 timber
	 *  made, 1 / 2 camps served") goes in pieces: the goal through its pattern, each deed's words on their own (as on the
	 *  research card, lower case inside the sentence); the table's patterns cannot hold a list of deeds. */
	FString LogTr(const FString& S)
	{
		static const FString Head = TEXT("Research goal: ");
		const int32 Colon = S.StartsWith(Head) ? S.Find(TEXT(": "), ESearchCase::CaseSensitive, ESearchDir::FromStart, Head.Len()) : INDEX_NONE;
		if (Colon == INDEX_NONE) { return WbT(S); }
		TArray<FString> Deeds;
		S.Mid(Colon + 2).ParseIntoArray(Deeds, TEXT(", "));
		for (FString& D : Deeds)
		{
			// "240 / 700 timber made": the numbers kept, the words translated
			int32 Sp = D.Find(TEXT(" / "));
			Sp = Sp == INDEX_NONE ? INDEX_NONE : D.Find(TEXT(" "), ESearchCase::CaseSensitive, ESearchDir::FromStart, Sp + 3);
			if (Sp == INDEX_NONE) { continue; }
			FString Words = D.Mid(Sp + 1);
			if (Words.IsEmpty()) { continue; }
			Words[0] = FChar::ToUpper(Words[0]);
			FString Tr = WbT(Words);
			if (Tr.Len() > 1 && Tr[0] == TEXT('I') && Tr[1] == TEXT('J')) { Tr[0] = TEXT('i'); Tr[1] = TEXT('j'); }
			else if (Tr.Len() > 0) { Tr[0] = FChar::ToLower(Tr[0]); }
			D = D.Left(Sp + 1) + Tr;
		}
		return WbT(S.Left(Colon)) + TEXT(": ") + FString::Join(Deeds, TEXT(", "));
	}
}

void FWbHud::LogPanel()
{
	LogRect = FWbRect();
	const FWbChain& Ch = Game->Chain();
	if (Ch.IsSandbox() || !Game->InGame()) { return; }
	const TArray<FWbLogLine>& All = Ch.Log();
	if (All.Num() == 0) { return; }
	const FWbLook& L = D.L;
	const double Tn = FPlatformTime::Seconds();
	// which lines: every open one (goals, waits, refusals), then the latest done ones up to seven in all, in the log's order
	const int32 MaxLines = int32(FWbTune::Get().F(TEXT("log.lines"), 7.0f));
	TArray<int32> Show;
	int32 Open = 0;
	for (int32 i = All.Num() - 1; i >= 0; --i) { if (!All[i].bDone) { ++Open; } }
	int32 DoneRoom = FMath::Max(1, MaxLines - Open);
	for (int32 i = All.Num() - 1; i >= 0; --i)
	{
		if (!All[i].bDone) { Show.Insert(i, 0); continue; }
		if (DoneRoom > 0) { Show.Insert(i, 0); --DoneRoom; }
	}
	while (Show.Num() > MaxLines + 2) { Show.RemoveAt(0); }
	// the panel's place: over the research card (the goal card), the same width, its left edge
	const float Wd = 330.0f, Pad = 10.0f, Mk = 16.0f, LineH = 17.0f, Gap = 4.0f;
	const FWbFont F = L.Name(12.5f);
	const float TextW = Wd - 2.0f * Pad - Mk - 14.0f;
	struct FRow { int32 I; TArray<FString> Lines; };
	TArray<FRow> Rows;
	float Ht = Pad * 2.0f - Gap;
	for (int32 I : Show)
	{
		FRow R; R.I = I;
		const FString Tr = LogTr(All[I].Text);
		R.Lines = WbWrap(D, Tr, F, TextW);
		Ht += R.Lines.Num() * LineH + Gap;
		Rows.Add(MoveTemp(R));
	}
	const float Bottom = GoalRect.W > 0.0f ? GoalRect.Y - 8.0f : (AgeMarkRect.W > 0.0f ? AgeMarkRect.Y - 8.0f : H - L.BarBottom - 8.0f);
	const FWbRect R(L.Margin - 6.0f, FMath::RoundToFloat(Bottom - Ht), Wd, Ht);
	LogRect = R;
	const FWbArrive Arrive(D, WbKey(TEXT("log_panel"), 1), R, EWbArrive::FromLeft);
	D.Card(R);
	Panes.Add(R);
	float Y = R.Y + Pad;
	GWbRawText = true;     // the lines are in the language already (wrapped after translating): drawn as they are
	for (const FRow& Rw : Rows)
	{
		const FWbLogLine& Ln = All[Rw.I];
		const float Hh = Rw.Lines.Num() * LineH;
		const FWbRect Lr(R.X + 4.0f, Y - 2.0f, R.W - 8.0f, Hh + 4.0f);
		// a new line, or one that just changed form: a plan wash that fades
		const float Age = float(Tn - Ln.At);
		if (Age < 2.5f) { D.Fill(Lr, L.AccentWash.MulA(FMath::Clamp(1.0f - Age / 2.5f, 0.0f, 1.0f)), 3.0f); }
		// a place: a click moves the camera there (the hover shows it is a link)
		EWbLook S = EWbLook::Normal;
		if (Ln.bPlace)
		{
			const FName Id(*FString::Printf(TEXT("log_go_%d"), Rw.I));
			S = Hit(Id, Lr);
			if (S == EWbLook::Hover || S == EWbLook::Pressed) { D.Fill(Lr, L.WellHover.WithA(0.7f), 3.0f); }
		}
		// the mark: an open goal's ring, a done one's tick, a wait's or refusal's stamp
		const float Cx = R.X + Pad + Mk * 0.5f, Cy = Y + LineH * 0.5f;
		if (Ln.bAlert && !Ln.bDone)
		{
			D.Fill(FWbRect(Cx - 6.0f, Cy - 6.0f, 12.0f, 12.0f), L.Stamp, 6.0f);
			D.TextBox(Cx - 6.0f, Cy - 7.0f, 14.0f, TEXT("!"), L.Number(10.5f), FWbCol(1, 1, 1, 1), 12.0f, 0.5f);
		}
		else if (Ln.bDone) { D.IconBold(FName(TEXT("check")), Cx - 6.5f, Cy - 6.5f, 13.0f, L.Accent, 0.6f); }
		else if (Ln.bGoal) { D.Stroke(FWbRect(Cx - 5.0f, Cy - 5.0f, 10.0f, 10.0f), L.Ink2, 5.0f, 1.6f, false); }
		else { D.Fill(FWbRect(Cx - 2.5f, Cy - 2.5f, 5.0f, 5.0f), L.Ink3, 2.5f); }
		const FWbCol Ink = Ln.bDone ? L.Ink3 : Ln.bAlert ? L.Stamp : L.Ink;
		float Ly = Y;
		for (const FString& T : Rw.Lines) { D.TextBox(R.X + Pad + Mk + 6.0f, Ly, LineH, T, F, Ink, TextW + 2.0f, 0.0f); Ly += LineH; }
		if (Ln.bPlace) { D.IconBold(FName(TEXT("arrow_right")), R.R() - Pad - 10.0f, Y + (LineH - 10.0f) * 0.5f, 10.0f, S == EWbLook::Hover ? L.Accent : L.Ink3, 0.5f); }
		Y += Hh + Gap;
	}
	GWbRawText = false;
}
