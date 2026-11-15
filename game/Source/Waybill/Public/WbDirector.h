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
 *     For the film (the railway's own trains; see docs/look.md):
 *       t=<seconds>    where the express is in its lap when the shot begins: seconds after it starts
 *                      from the platform (the "T" of docs/core/hollowbrook.md; negative = still
 *                      standing, that long before it starts). On a hard cut the railway is run
 *                      forward to that moment, so the train is always where the shot needs it.
 *       cam=x,y,z      where the camera stands, in map metres (a tripod, or with cam=a>b a crane or
 *                      dolly move); a "g" after z means above the ground there: cam=120,204,8g.
 *                      It then looks at look= (or at the train), and dist, bearing and pitch follow.
 *       track=<n>[.<v>]  aim at vehicle v (0 = the engine) of train n (1 = the express)
 *       lead=<m>       aim that far ahead of the vehicle's middle (negative = behind); may move: lead=2>-2
 *       lift=<m>       aim that far above the rail (default 1.6)
 *       lag=<rate>     the operator follows a little late: how fast the aim catches up, per second
 *                      (0 = locked on; 3 to 6 looks like a hand on a fluid head)
 *       mix=<0..1>     how much of the aim is the train, the rest is look= (default 1); may move
 *       focus=train|look|<m>   where the sharp band lies: on the tracked vehicle, on the aim point
 *                      (default), or at a fixed distance from the lens
 *
 *     For the film of two years (WbFuture.h):
 *       mt=<seconds>   where the maglev is when the shot begins: seconds after it leaves its station on
 *                      the outward trip (negative: before; -24 to 0 it stands at the platform)
 *       track=m[.<v>]  aim at car v of the maglev (0 = the lead car)
 *       clock=<seconds>  game time when the shot begins, in seconds since the map was loaded: the
 *                      railway is run forward to it on the cut (the film's own 1905 line, -wbfilmrail)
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
	/** track=m: the maglev, where a train's number would stand. */
	static constexpr int32 MaglevTrack = 1000;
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
		FString FollowWhat;         // follow=air|air2|ship...: a ship or aircraft (FWbModes::FollowPoint)
		// film keys
		bool bHasLap = false;
		double Lap = 0.0;           // t=
		bool bCam = false, bCamAboveGround = false;
		FVector CamFrom = FVector::ZeroVector, CamTo = FVector::ZeroVector;
		int32 Track = 0, TrackVehicle = 0;
		double LeadFrom = 0.0, LeadTo = 0.0, Lift = 1.6, Lag = 0.0, MixFrom = 1.0, MixTo = 1.0;
		int32 FocusMode = 0;        // 0 the aim point, 1 the tracked vehicle, 2 a fixed distance
		double FocusM = 0.0;
		bool bHasMag = false, bHasClock = false;
		double Mag = 0.0, Clock = 0.0;   // mt=, clock=
	};

	/** Everything a shot asks for at one moment. */
	struct FFrame
	{
		FWbCamPose Pose;
		bool bUser = false;
		bool bCam = false, bCamAboveGround = false;
		FVector Cam = FVector::ZeroVector;
		int32 Track = 0, TrackVehicle = 0;
		double Lead = 0.0, Lift = 1.6, Lag = 0.0, Mix = 1.0;
		int32 FocusMode = 0;
		double FocusM = 0.0;
	};

	bool LoadFile(const FString& Path);
	bool LoadText(const FString& Text, const FString& SourceName);

	double GetDuration() const { return Total; }
	const TArray<FShot>& GetShots() const { return Shots; }
	TArray<FEvent>& GetEvents() { return Events; }
	int32 ShotIndexAt(double Time) const;
	/** The pose at a time, and whether that time is the first moment of a hard cut. */
	FWbCamPose Evaluate(double Time, bool* bOutUser = nullptr) const;
	/** The same, with the film keys. */
	void EvaluateFrame(double Time, FFrame& Out) const;

private:
	TArray<FShot> Shots;
	TArray<FEvent> Events;
	double Total = 0.0;
};
