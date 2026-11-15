// Graphics presets that change what the game holds in memory, not only how it looks (big maps and memory, night 3),
// and the frame-time governor that holds the monitor's refresh (perf-gpu, quality pass).
#pragma once

#include "CoreMinimal.h"

/** The graphics switches of Settings, Graphics (FWbSettings' fields, same meaning: 0 Low to 3 Ultra, 3 as made). */
struct FWbGraphicsLevels
{
	int32 Shadows = 3, Gi = 3, Cover = 3, Life = 3, Aa = 3, ViewDist = 3, Textures = 3;
};

/** What the governor is doing this frame (the settings screen's live line). */
struct FWbGovernorNow
{
	float ScreenPct = 100.0f;    // the share of the screen's width rendered, before the upscaler makes it whole
	float GpuMs = 0.0f;          // the card's time for the last frame
	float GameMs = 0.0f;         // the game thread's
	float FrameMs = 0.0f;        // the whole frame, present to present
	float TargetMs = 0.0f;       // what the governor holds the card's time under
	bool bGpuBound = true;       // false: the game thread is the limit, and a lower resolution would not help
};

/**
 * The memory side of Settings, Graphics. Levels run 0 Low to 3 Ultra (3 is the game as it was made).
 *  - Light (global illumination): every level traces Lumen's own distance fields with the card's ray tracing off (since
 *    15 November: the same light from the game camera, 6 to 8 ms less at 3440 x 1440, and its structures freed: 2.2 GB
 *    on the 4 km county); tune graphics.hwrt 1 gives High and Ultra hardware ray tracing back. Low also renders at
 *    75 % of the screen, upscaled.
 *  - Textures: the texture and Nanite streaming pools (how much of the art stays sharp on the card).
 *  - View distance: how fine the land is round the camera (terrain.cell_px), how far the ground's fine detail reaches
 *    (ground.window_m).
 * Recommended(): the level for this card's video memory, used until the player picks one.
 */
namespace WbGraphics
{
	WAYBILL_API void Apply(int32 Gi, int32 Textures, int32 ViewDist);
	/** 3 for 14 GB of video memory or more, 2 from 10 GB, 1 from 6 GB, else 0. */
	WAYBILL_API int32 Recommended();
	/** The card's dedicated video memory in MB (0 when unknown). */
	WAYBILL_API int64 VideoMemoryMB();

	/**
	 * The frame-time governor: Unreal's dynamic resolution holds the card's time under the monitor's refresh
	 * (TargetHz, 0 = the refresh of the display the window is on), rendering between MinScreenPct and 100 % of the
	 * screen and letting the temporal upscaler make the picture whole. It reacts to the card only: when the game
	 * thread is the limit the resolution stays where it is (a smaller picture would not help). On by default.
	 */
	WAYBILL_API void SetGovernor(bool bOn, float TargetHz, int32 MinScreenPct);
	/** Whether anyone (the settings) has set the governor yet; the game mode turns it on by default when not. */
	WAYBILL_API bool GovernorWasSet();
	/** False while the governor is off. */
	WAYBILL_API bool GovernorNow(FWbGovernorNow& Out);
	/** The refresh rate of the display the game's window is on (60 when unknown). */
	WAYBILL_API float DisplayHz();
	/** What each preset sets (0 Low .. 3 Ultra). */
	WAYBILL_API void Preset(int32 Level, FWbGraphicsLevels& Out);
	/**
	 * The card's time a switch at a level costs against Ultra, in ms at 3440 x 1440, as measured on an RX 9070 XT
	 * (docs/perf/presets.md): negative saves. Switch: "Shadows", "Gi", "Cover", "Life", "Aa", "ViewDist", "Textures".
	 * 0 where nothing was measured.
	 */
	WAYBILL_API float CostMs(const TCHAR* Switch, int32 Level);
}
