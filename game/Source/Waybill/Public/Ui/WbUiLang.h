// One table per language, keyed by the English text itself:
//
//   game/Content/Ui/Lang/nl*.txt      pairs of lines   en: <English>   nl: <Dutch>   (blank line between, # comments)
//
// An English entry may hold {1} .. {9}: they match any text (a number, a name) and stand where the Dutch puts them, so
// "Track {1} m" -> "Spoor {1} m" translates every length, and the core's "why not" sentences translate with their numbers.
//
// Every text the interface draws goes through the table at the draw layer (FWbDraw::Text, TextW), so a window needs no
// change to be translated; code that builds a sentence for elsewhere (the loading screen, a log) calls WbT itself.
#pragma once

#include "CoreMinimal.h"

/** The language in use ("en", "nl"). */
WAYBILL_API const FString& WbLanguage();
/** Switch language: reads game/Content/Ui/Lang/<code>*.txt (English needs no table). */
WAYBILL_API void WbSetLanguage(const FString& Code);
/** A text in the language in use: the table's exact entry, else a pattern's, else the English unchanged. */
WAYBILL_API FString WbT(const FString& English);
WAYBILL_API FString WbT(const TCHAR* English);
/** The draw layer's lookup: true and Out set when S translates; false (Out untouched) in English or for a miss. */
WAYBILL_API bool WbTrDraw(const FString& S, FString& Out);
/** 1c: while true the draw layer draws texts as given (the lines of a paragraph that was translated whole and then
 *  wrapped: a line on its own is not in the table). Set it only around such lines (FWbHud::Para). */
WAYBILL_API extern bool GWbRawText;
/** The languages there are, as their own names say them ("English", "Nederlands"), with their codes. */
WAYBILL_API const TArray<TPair<FString, FString>>& WbLanguages();
