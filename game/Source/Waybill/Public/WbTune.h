// Look tuning: named numbers and colours with defaults in code and overrides from text.
#pragma once

#include "CoreMinimal.h"

/**
 * Every look constant worth arguing about is read through here, so variants can be compared
 * without a rebuild:
 *
 *     Content/Data/tune.txt        committed project-wide overrides (optional)
 * -tune=<file> overrides for one run (tools/buildpc/ue-cycle.sh --tune)
 *     wb.Set <key> <value>         console, live
 *
 * A file is "key = value" lines; "#" starts a comment. A value is one number, or three or four
 * numbers separated by commas or spaces for a colour or vector.
 */
class WAYBILL_API FWbTune
{
public:
	static FWbTune& Get();

	float F(const TCHAR* Key, float Default) const;
	FLinearColor C(const TCHAR* Key, const FLinearColor& Default) const;
	bool Has(const TCHAR* Key) const { return Values.Contains(FName(Key)); }

	void Set(const FString& Key, const FString& Value);
	void LoadFile(const FString& Path);
	/** Bumped on every change; cheap way for a system to know it must re-read. */
	uint32 Revision = 1;

	/** Keys that were asked for, with the value in effect: written into the run report. */
	FString Dump() const;

private:
	TMap<FName, FVector4f> Values;
	mutable TMap<FName, FVector4f> Seen;
};
