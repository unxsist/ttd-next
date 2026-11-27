// The language tables (see WbUiLang.h).
#include "Ui/WbUiLang.h"
#include "Ui/WbUiCore.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	// FString keys in a TMap compare without case by default: "No longer sold" and "no longer sold" would be one entry.
	struct FCaseKeyFuncs : BaseKeyFuncs<TPair<FString, FString>, FString, false>
	{
		static const FString& GetSetKey(const TPair<FString, FString>& Element) { return Element.Key; }
		static bool Matches(const FString& A, const FString& B) { return A.Equals(B, ESearchCase::CaseSensitive); }
		static uint32 GetKeyHash(const FString& Key) { return FCrc::StrCrc32(*Key); }
	};
	using FCaseMap = TMap<FString, FString, FDefaultSetAllocator, FCaseKeyFuncs>;

	struct FPattern
	{
		TArray<FString> Parts;      // the literal pieces between the holes: Parts.Num() == Holes.Num() + 1
		TArray<int32> Holes;        // the hole numbers (1..9), in English order
		TArray<bool> Numeric;       // a hole written {n#} holds a number only ("{1#} of {2#}": "12 of 30", not "Click of ...")
		FString Out;                // the translation, with {n}
		int32 Literal = 0;          // letters of literal text (longer patterns are tried first)
	};
	struct FTable
	{
		FString Code = TEXT("en");
		FCaseMap Exact;
		TArray<FPattern> Patterns;
	};
	FTable GTable;
	TSet<FString> GOutputs;     // every translation in the table (a text already in the language is not a miss)
	TSet<FString> GMadeOutputs; // s3c: sentences the patterns made ("Trein 1: Op weg naar Lommek"), drawn again later: not a miss
	FCaseMap GDrawCache;        // game thread: what the draw layer asked, and the answer ("" = no translation)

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
				P.Numeric.Add(false);
				At += 3;
				continue;
			}
			if (En[At] == TEXT('{') && At + 3 < En.Len() && FChar::IsDigit(En[At + 1]) && En[At + 2] == TEXT('#') && En[At + 3] == TEXT('}'))
			{
				P.Parts.Add(Lit); Lit.Reset();
				P.Holes.Add(En[At + 1] - TEXT('0'));
				P.Numeric.Add(true);
				At += 4;
				continue;
			}
			Lit.AppendChar(En[At]);
			++At;
		}
		P.Parts.Add(Lit);
		P.Out = Out;
		for (const FString& Pt : P.Parts) { for (TCHAR C : Pt) { P.Literal += FChar::IsAlpha(C) ? 1 : 0; } }
		// A pattern with almost no words of its own would match anything: not kept.
		return P.Holes.Num() > 0 && P.Literal >= 2;
	}

	bool Lookup(const FString& S, FString& Out, int32 Depth = 0);

	/** A hole's text in the language in use: "coal" in "Nobody carries Marlvale Colliery's coal" is the table's "Coal". */
	FString HoleText(const FString& Hole, int32 Depth)
	{
		if (Depth >= 2) { return Hole; }
		FString Tr;
		if (Lookup(Hole, Tr, Depth + 1)) { return Tr; }
		if (Hole.Len() > 1 && FChar::IsLower(Hole[0]))
		{
			FString Cap = Hole;
			Cap[0] = FChar::ToUpper(Cap[0]);
			if (Lookup(Cap, Tr, Depth + 1) && Tr.Len() > 0)
			{
				// Dutch keeps nouns in lower case inside a sentence too ("IJzererts" -> "ijzererts")
				Tr[0] = FChar::ToLower(Tr[0]);
				if (Tr.Len() > 1 && Tr[0] == TEXT('i') && Tr[1] == TEXT('J')) { Tr[1] = TEXT('j'); }
				return Tr;
			}
		}
		return Hole;
	}

	bool MatchPattern(const FPattern& P, const FString& S, FString& Out, int32 Depth)
	{
		// Night 5: Unreal's StartsWith says false for an empty prefix, so every pattern that begins with a hole ("{1} a month",
		// "{1} of {2} years", "{1} / tile") never matched in the game; the empty start matches anything.
		if (!P.Parts[0].IsEmpty() && !S.StartsWith(P.Parts[0], ESearchCase::CaseSensitive)) { return false; }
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
			// a hole holds a name or a number, never a following sentence (the core appends sentences)
			const FString& Got = Caught[FMath::Clamp(P.Holes[h], 0, 9)];
			if (Got.Contains(TEXT(". "), ESearchCase::CaseSensitive)) { return false; }
			if (P.Numeric[h])
			{
				bool bDigit = false, bOther = false;
				for (TCHAR C : Got) { bDigit |= FChar::IsDigit(C); bOther |= !(FChar::IsDigit(C) || C == TEXT(',') || C == TEXT('.') || C == TEXT('-') || C == TEXT('+')); }
				if (!bDigit || bOther) { return false; }
			}
			// a hole at an open end ("{1} of {2}") holds a few words at most, or "Click to build the airport" would read
			// as "{1} to {2}"
			if ((h == 0 && P.Parts[0].IsEmpty()) || (h + 1 == P.Holes.Num() && Next.IsEmpty()))
			{
				int32 Spaces = 0;
				for (TCHAR C : Got) { Spaces += C == TEXT(' ') ? 1 : 0; }
				FString Whole;
				if (Spaces > 4 && (Depth >= 1 || !Lookup(Got, Whole, Depth + 1))) { return false; }   // unless it is a sentence of its own ("In Marlvale: The ground here rises 4 m ...")
			}
			At = End + Next.Len();
		}
		if (P.Holes.Num() == 0 || At != S.Len()) { if (At != S.Len()) { return false; } }
		Out = P.Out;
		for (int32 n = 1; n <= 9; ++n) { if (!Caught[n].IsEmpty()) { Out.ReplaceInline(*FString::Printf(TEXT("{%d}"), n), *HoleText(Caught[n], Depth), ESearchCase::CaseSensitive); } }
		return true;
	}

	/** The translation of S with its leading and trailing spaces kept; false when there is none. */
	bool Lookup(const FString& S, FString& Out, int32 Depth)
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
			for (const FPattern& P : GTable.Patterns) { if (MatchPattern(P, Core, Tr, Depth)) { bHit = true; break; } }
			if (!bHit && Depth == 0 && Core.Contains(TEXT(". "), ESearchCase::CaseSensitive))
			{
				// Several sentences: each on its own ("About 300 people a month would travel ... You carry none of them ...")
				TArray<FString> Sentences;
				int32 From = 0;
				for (int32 i = 0; i + 1 < Core.Len(); ++i)
				{
					if (Core[i] == TEXT('.') && Core[i + 1] == TEXT(' ')) { Sentences.Add(Core.Mid(From, i + 1 - From)); From = i + 2; ++i; }
				}
				Sentences.Add(Core.Mid(From));
				int32 Hits = 0;
				for (FString& One : Sentences)
				{
					FString OneTr;
					if (Lookup(One, OneTr, 1)) { One = MoveTemp(OneTr); ++Hits; }
				}
				if (Hits == 0) { return false; }
				Tr = FString::Join(Sentences, TEXT(" "));
				bHit = true;
			}
			if (!bHit)
			{
				// A text made of a known piece and a name or a number ("The first train reaches " + a town, "The Gazette · "
				// + a date): the longest known beginning that ends between words, the rest kept (or translated if known).
				// A one-word beginning only when the rest holds no words ("Track 310 m"), so no sentence comes out half
				// Dutch, half English.
				for (int32 Cut = Core.Len() - 1; Cut > 0 && !bHit; --Cut)
				{
					if (Core[Cut] != TEXT(' ')) { continue; }
					const FString Head = Core.Left(Cut).TrimEnd();
					const FString* Known = GTable.Exact.Find(Head);
					if (!Known) { continue; }
					const FString Rest = Core.Mid(Cut + 1);
					bool bRestWords = false;
					int32 Run = 0;
					for (TCHAR C : Rest) { Run = FChar::IsAlpha(C) ? Run + 1 : 0; bRestWords |= Run >= 3; }
					int32 HeadWords = 1;
					for (TCHAR C : Head) { HeadWords += C == TEXT(' ') ? 1 : 0; }
					if (HeadWords < 2 && bRestWords) { break; }
					Tr = *Known + TEXT(" ") + HoleText(Rest, Depth);
					bHit = true;
				}
			}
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
	GOutputs.Reset();
	for (const auto& KV : T.Exact) { GOutputs.Add(KV.Value); }
	GTable = MoveTemp(T);
}

FString WbT(const FString& English)
{
	FString Out;
	if (!Lookup(English, Out)) { return English; }
	if (IsInGameThread()) { if (GMadeOutputs.Num() > 6000) { GMadeOutputs.Reset(); } GMadeOutputs.Add(Out); }     // s3c: drawn later as it is
	return Out;
}

FString WbT(const TCHAR* English) { return WbT(FString(English)); }

bool GWbRawText = false;

bool WbTrDraw(const FString& S, FString& Out)
{
	if (GWbRawText) { return false; }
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
	if (bHit)
	{
		if (GMadeOutputs.Num() > 6000) { GMadeOutputs.Reset(); }
		GMadeOutputs.Add(Tr);
		Out = MoveTemp(Tr);
	}
	else
	{
		// Every text on screen must be in the table: a miss is logged once (scripts collect them: tools/game/scripts/nl_check.txt).
		// s3c (M16's log: "untranslated (nl): Lommek", "Esc", "Ctrl+N"): one word alone is a name or a key, never a miss;
		// a sentence a pattern made is in the language already
		bool bWord = false;
		for (TCHAR C : S) { if (FChar::IsLower(C)) { bWord = true; break; } }
		const bool bOneWord = !S.TrimStartAndEnd().Contains(TEXT(" "));
		if (bWord && !bOneWord && !GOutputs.Contains(S) && !GMadeOutputs.Contains(S)) { UE_LOG(LogTemp, Display, TEXT("LogWb: untranslated (%s): %s"), *GTable.Code, *S); }
	}
	return bHit;
}
