// Plays a shot list from a text file: the camera for captures and the showcase.
#pragma once

#include "CoreMinimal.h"
#include "WbCamera.h"

/**
 * Shot list format (Content/Data/shots/*.txt). One statement per line, "#" starts a comment.
 * Positions are map metres (x east, y north), angles are degrees.
 *
 *   shot <name> dur=<seconds> [key=value ...]
 *       look=x,y[,z]   what the camera looks at; z defaults to the ground there
 *       dist=<m>       camera distance from that point
 *       bearing=<deg>  compass direction the camera looks toward (0 north, 90 east)
 *       pitch=<deg>    tilt below the horizon (40 is the classic view)
 *       fov=<deg>      horizontal field of view (15 is the classic long lens)
 *       blur=<x>       tilt-shift strength (1 is the gameplay amount)
 *     Any of these may move: key=from>to, for example dist=1900>700 or bearing=0>35.
 *     A key that is left out keeps the value the previous shot ended with.
 *       ease=linear|in|out|inout   how the move runs (default inout)
 *       cut=0          continue from the previous shot without a cut (default is a hard cut)
 *       user=1         drive the player camera's target instead (exercises the real camera
 *                      easing and limits, as mouse and keyboard would)
 *       still=<0..1>   where in the shot the "shots" mode takes its still (default 0.5)
 *       follow=<n>     keep the look-at point on train n (1 = the first train); look= is then ignored
 *
 *   at <seconds> <event>      an event, timed from the start of the shot above it
 *       season <0..1> [over <seconds>]     set the season, or glide to it
 *       seasonrun <seconds per year>       let the year run; 0 stops
 *       still <name>                       save a full-resolution still
 *       cmd <console command>
 */
class WAYBILL_API FWbDirector
{
public:
	struct FEvent
	{
		double Time = 0.0;          // seconds from the start of the list
		FString Verb;
		TArray<FString> Args;
		bool bFired = false;
	};

	struct FShot
	{
		FString Name;
		double Start = 0.0, Duration = 5.0;
		FWbCamPose From, To;
		int32 Ease = 3;             // 0 linear, 1 in, 2 out, 3 inout
		bool bCut = true;
		bool bUser = false;
		double StillAt = 0.5;
		int32 Follow = 0;           // train number, 0 = none
	};

	bool LoadFile(const FString& Path);
	bool LoadText(const FString& Text, const FString& SourceName);

	double GetDuration() const { return Total; }
	const TArray<FShot>& GetShots() const { return Shots; }
	TArray<FEvent>& GetEvents() { return Events; }
	int32 ShotIndexAt(double Time) const;
	/** The pose at a time, and whether that time is the first moment of a hard cut. */
	FWbCamPose Evaluate(double Time, bool* bOutUser = nullptr) const;

private:
	TArray<FShot> Shots;
	TArray<FEvent> Events;
	double Total = 0.0;
};
