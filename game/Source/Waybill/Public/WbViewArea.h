// popin (night 5): the ground the camera sees, for everything that is grown in chunks near the camera.
#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * The woods, hedges and road surfaces were grown within a distance of the camera itself. Through the long lens (15
 * degrees) everything on screen is at about the same distance from it, so the whole picture crossed that line at once
 * while zooming: every tree in view thinned, swapped or went in the same frame. And a sphere round the camera is
 * mostly ground behind and beside it that is never seen.
 *
 * The view area is the ground the screen shows (the four corners of the picture traced down to the land), in map
 * metres, plus a margin ahead (popin.margin, a fifth of the area's size, popin.margin_min 160 to popin.margin_max 900 metres) so a pan or a
 * zoom step out finds its chunks already grown. A chunk is wanted while it is in the area; it is let go once it is
 * well outside it (woods.let_go times the margin, and kept woods.keep_s seconds first). Nothing depends on the camera's distance, so zooming in and out
 * changes only how much is wanted at the edges, never what is drawn in the middle.
 */
struct WAYBILL_API FWbViewArea
{
	bool bValid = false;
	FVector2D Corner[4];          // the picture's corners on the ground (map metres): top left, top right, bottom right, bottom left
	FVector2D Look = FVector2D::ZeroVector;   // the middle of the picture on the ground
	FVector Eye = FVector::ZeroVector;        // the camera (map metres)
	double MPerPx = 0.1;          // metres a pixel at the middle of the picture
	double Size = 0.0;            // the area's longest side (metres)
	double Margin = 0.0;          // the margin grown ahead (metres)
	double FarLo = 0.8, FarHi = 1.3;          // popin.far_mpp_lo / _hi, read once in Now() (PastFar runs per chunk)

	/**
	 * The area seen by the first player's camera now. GroundAt gives the land's height (map metres). Rays that miss the
	 * land (above the horizon) stop at MaxReachM from the camera.
	 */
	static FWbViewArea Now(const UWorld* World, TFunctionRef<double(double X, double Y)> GroundAt, double MaxReachM = 12000.0);

	/** Distance (metres) from the rectangle [Min, Max] to the area; 0 when they overlap. */
	double DistToRect(const FVector2D& Min, const FVector2D& Max) const;
	/** Distance (metres) from a point to the area; 0 inside. */
	double DistToPoint(const FVector2D& P) const;
	/** The box round the area grown by Extra metres. */
	FBox2D Bounds(double Extra) const;
	/**
	 * Zoomed out so far that the ground's own painting takes over (the overview): true when this chunk is past its own
	 * metres-a-pixel, somewhere between popin.far_mpp_lo and popin.far_mpp_hi by a hash of the chunk (Salt: one per kind
	 * of chunk), so the chunks hand over one by one across a band of zoom instead of all at once. bHave: the chunk is
	 * drawn now (it goes 5 % further out than it comes).
	 */
	bool PastFar(const FIntPoint& Cell, uint32 Salt, bool bHave) const;
};
