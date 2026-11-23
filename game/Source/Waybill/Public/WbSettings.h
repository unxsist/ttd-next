// The player's settings (Settings screen), kept in Saved/Settings/settings.json, and the graphics presets.
#pragma once

#include "CoreMinimal.h"

struct WAYBILL_API FWbSettings
{
	/** 0 Low, 1 Medium, 2 High, 3 Top. Medium and below never use Lumen or ray tracing. Load() sets the default from
	 *  the graphics card (WbGraphics::DefaultPreset) until the player picks one. */
	int32 Preset = 2;
	/** "en" or "nl". Empty: the system's language decides (Dutch when Windows is Dutch). */
	FString Language;
	/** Trains may take 90-degree turns (a core setting, as OpenTTD's). */
	bool bAllow90 = true;
	/** land adjusts: the land shapes itself under track, stations, depots and bridge ends (off: TTD's foundations). */
	bool bAdjustLand = true;
	/** Interface size in percent (90..140). */
	int32 UiScalePct = 100;
	/** Sound volume in percent (0..100) and mute (M); WbAudio applies them. */
	int32 VolumePct = 100;
	bool bMuted = false;
	/** sound-3 (2b): the music's own volume in percent (0 = no music), on top of VolumePct; audio.music 0 turns it off. */
	int32 MusicPct = 60;
	/** 1c round 3: the "First steps" card closed for good (the handbook's contents page brings it back). */
	bool bStepsOff = false;
	/** ui-alive (2b): the interface's motion: cards arriving, buttons lifting, goods flying, flourishes, live windows.
	 *  Off: everything is at its place at once. */
	bool bUiMotion = true;

	void Load();
	void Save() const;
	/** The file (scripts use their own, so a test never changes the player's). */
	static FString File();
	/** The language in effect: the setting, else the system's. */
	FString EffectiveLanguage() const;
};

namespace WbGraphics
{
	/** Applies a preset: shadows, global illumination, reflections, anti-aliasing, view distance of the details. */
	WAYBILL_API void ApplyPreset(int32 Preset);
	WAYBILL_API const TCHAR* PresetName(int32 Preset);
	/** The preset for a player who has not chosen: Top with 10 GB or more of video memory, High from 5.5 GB, else Medium. */
	WAYBILL_API int32 DefaultPreset();
}
