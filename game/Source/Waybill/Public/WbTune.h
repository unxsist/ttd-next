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
 *
 * A key "cvar.<name>" sets that console variable when the world starts, for example
 *     cvar.r.Lumen.HardwareRayTracing = 0
 * which is how renderer variants are compared in the packaged build without rebuilding it.
 */
class WAYBILL_API FWbTune
{
public:
	static FWbTune& Get();

	float F(const TCHAR* Key, float Default) const;
	FLinearColor C(const TCHAR* Key, const FLinearColor& Default) const;
	bool Has(const TCHAR* Key) const { return Values.Contains(FName(Key)); }
	/** Every override whose key starts with Prefix: (key without the prefix, first number). */
	void ForEachPrefixed(const TCHAR* Prefix, TFunctionRef<void(const FString&, float)> Fn) const;

	void Set(const FString& Key, const FString& Value);
	void LoadFile(const FString& Path);
	/** Bumped on every change; cheap way for a system to know it must re-read. */
	uint32 Revision = 1;

	/** Keys that were asked for, with the value in effect: written into the run report. */
	FString Dump() const;

private:
	TMap<FName, FVector4f> Values;
	mutable TMap<FName, FVector4f> Seen;
	// rail: F() and C() are called from parallel loops (the ground cover's Grow); two threads adding to Seen
	// at once crashed a start ("Assertion failed: !AllocationFlags[Index]", 2026-11-13).
	mutable FCriticalSection SeenLock;
};
