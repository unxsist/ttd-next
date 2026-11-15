// The language tables (see WbUiLang.h).
#include "Ui/WbUiLang.h"
#include "Ui/WbUiCore.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	struct FPattern
	{
		TArray<FString> Parts;      // the literal pieces between the holes: Parts.Num() == Holes.Num() + 1
		TArray<int32> Holes;        // the hole numbers (1..9), in English order
		FString Out;                // the translation, with {n}
		int32 Literal = 0;          // letters of literal text (longer patterns are tried first)
	};
	struct FTable
	{
		FString Code = TEXT("en");
		TMap<FString, FString> Exact;
		TArray<FPattern> Patterns;
	};
	FTable GTable;
	TMap<FString, FString> GDrawCache;        // game thread: what the draw layer asked, and the answer ("" = no translation)

	bool Compile(const FString& En, const FString& Out, FPattern& P)
	{
		int32 At = 0;
		FString Lit;
		while (At < En.Len())
		{
			if (En[At] == TEXT('{') && At + 2 < En.Len() && FChar::IsDigit(En[At + 1]) && En[At + 2] == TEXT('}'))
			{
				P.Parts.Add(Lit); Lit.Reset();
				P.Holes.Add(En[At + 1] - TEXT('0'));
				At += 3;
				continue;
			}
			Lit.AppendChar(En[At]);
			++At;
		}
		P.Parts.Add(Lit);
		P.Out = Out;
		for (const FString& Pt : P.Parts) { for (TCHAR C : Pt) { P.Literal += FChar::IsAlpha(C) ? 1 : 0; } }
		// A pattern with almost no words of its own would match anything: not kept.
		return P.Holes.Num() > 0 && P.Literal >= 3;
	}

	bool MatchPattern(const FPattern& P, const FString& S, FString& Out)
	{
		if (!S.StartsWith(P.Parts[0], ESearchCase::CaseSensitive)) { return false; }
		int32 At = P.Parts[0].Len();
		FString Caught[10];
		for (int32 h = 0; h < P.Holes.Num(); ++h)
		{
			const FString& Next = P.Parts[h + 1];
			int32 End;
			if (h + 1 == P.Holes.Num() && Next.IsEmpty()) { End = S.Len(); }
			else if (h + 1 == P.Holes.Num())
			{
				// the last literal ends the text
				if (!S.EndsWith(Next, ESearchCase::CaseSensitive) || S.Len() - Next.Len() < At) { return false; }
				End = S.Len() - Next.Len();
			}
			else
			{
				End = S.Find(Next, ESearchCase::CaseSensitive, ESearchDir::FromStart, At);
				if (End == INDEX_NONE) { return false; }
			}
			if (End <= At) { return false; }      // a hole holds something
			Caught[FMath::Clamp(P.Holes[h], 0, 9)] = S.Mid(At, End - At);
			At = End + Next.Len();
		}
		if (P.Holes.Num() == 0 || At != S.Len()) { if (At != S.Len()) { return false; } }
		Out = P.Out;
		for (int32 n = 1; n <= 9; ++n) { if (!Caught[n].IsEmpty()) { Out.ReplaceInline(*FString::Printf(TEXT("{%d}"), n), *Caught[n], ESearchCase::CaseSensitive); } }
		return true;
	}

	/** The translation of S with its leading and trailing spaces kept; false when there is none. */
	bool Lookup(const FString& S, FString& Out)
	{
		if (GTable.Code == TEXT("en") || S.IsEmpty()) { return false; }
		bool bWord = false;
		for (TCHAR C : S) { if (FChar::IsAlpha(C)) { bWord = true; break; } }
		if (!bWord) { return false; }
		int32 L = 0, R = S.Len();
		while (L < R && FChar::IsWhitespace(S[L])) { ++L; }
		while (R > L && FChar::IsWhitespace(S[R - 1])) { --R; }
		const FString Core = (L == 0 && R == S.Len()) ? S : S.Mid(L, R - L);
		FString Tr;
		if (const FString* Found = GTable.Exact.Find(Core)) { Tr = *Found; }
		else
		{
			bool bHit = false;
			for (const FPattern& P : GTable.Patterns) { if (MatchPattern(P, Core, Tr)) { bHit = true; break; } }
			if (!bHit) { return false; }
		}
		// The holes may themselves be texts the table knows (a cargo's name in a sentence).
		Out = (L > 0 ? S.Left(L) : FString()) + Tr + (R < S.Len() ? S.Mid(R) : FString());
		return true;
	}
}

const FString& WbLanguage() { return GTable.Code; }

const TArray<TPair<FString, FString>>& WbLanguages()
{
	static const TArray<TPair<FString, FString>> List = { { TEXT("en"), TEXT("English") }, { TEXT("nl"), TEXT("Nederlands") } };
	return List;
}

void WbSetLanguage(const FString& Code)
{
	FTable T;
	T.Code = Code.IsEmpty() ? FString(TEXT("en")) : Code;
	GDrawCache.Reset();
	if (T.Code != TEXT("en"))
	{
		const FString Dir = FWbUiTheme::Dir() / TEXT("Lang");
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Dir / (T.Code + TEXT("*.txt"))), true, false);
		Files.Sort();
		for (const FString& F : Files)
		{
			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *(Dir / F))) { continue; }
			TArray<FString> Lines;
			Text.ParseIntoArrayLines(Lines, false);
			FString En;
			const FString Tag = T.Code + TEXT(":");
			for (const FString& Raw : Lines)
			{
				if (Raw.StartsWith(TEXT("#"))) { continue; }
				if (Raw.StartsWith(TEXT("en:"))) { En = Raw.Mid(3).TrimStartAndEnd(); continue; }
				if (Raw.StartsWith(Tag) && !En.IsEmpty())
				{
					const FString Tr = Raw.Mid(Tag.Len()).TrimStartAndEnd();
					if (!Tr.IsEmpty())
					{
						FPattern P;
						if (En.Contains(TEXT("{")) && Compile(En, Tr, P)) { T.Patterns.Add(MoveTemp(P)); }
						else { T.Exact.Add(En, Tr); }
					}
					En.Reset();
				}
			}
		}
		T.Patterns.Sort([](const FPattern& A, const FPattern& B) { return A.Literal > B.Literal; });
		UE_LOG(LogTemp, Display, TEXT("LogWb: interface: language %s: %d texts, %d patterns from %d files"), *T.Code, T.Exact.Num(), T.Patterns.Num(), Files.Num());
	}
	GTable = MoveTemp(T);
}

FString WbT(const FString& English)
{
	FString Out;
	return Lookup(English, Out) ? Out : English;
}

FString WbT(const TCHAR* English) { return WbT(FString(English)); }

bool WbTrDraw(const FString& S, FString& Out)
{
	if (GTable.Code == TEXT("en") || S.IsEmpty() || !IsInGameThread()) { return false; }
	if (const FString* Known = GDrawCache.Find(S))
	{
		if (Known->IsEmpty()) { return false; }
		Out = *Known;
		return true;
	}
	if (GDrawCache.Num() > 6000) { GDrawCache.Reset(); }      // numbers that change every frame (a price while dragging)
	FString Tr;
	const bool bHit = Lookup(S, Tr);
	GDrawCache.Add(S, bHit ? Tr : FString());
	if (bHit) { Out = MoveTemp(Tr); }
	return bHit;
}
