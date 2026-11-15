// Graphics presets that change what the game holds in memory, not only how it looks (big maps and memory, night 3).
#pragma once

#include "CoreMinimal.h"

/**
 * The memory side of Settings, Graphics. Levels run 0 Low to 3 Ultra (3 is the game as it was made).
 *  - Light (global illumination): Ultra and High trace the scene's real geometry on the card (hardware ray tracing
 *    for Lumen); Medium and Low trace Lumen's own distance fields and switch ray tracing off, which frees its
 *    structures (2.2 GB on the 4 km county). Low also renders at 75 % of the screen, upscaled.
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
}
