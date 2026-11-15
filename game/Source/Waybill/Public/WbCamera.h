// The classic tilted long-lens camera with tilt-shift depth of field.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "WbCamera.generated.h"

class UCameraComponent;

/** Everything that defines a view. Map metres and compass degrees. */
struct FWbCamPose
{
	FVector2D Look = FVector2D(256.0, 232.0);   // the ground point the camera looks at (x east, y north)
	double LookZ = TNumericLimits<double>::Lowest();   // metres; Lowest() = follow the ground
	double Bearing = 0.0;    // compass direction the camera looks toward (0 = north)
	double Pitch = 40.0;     // degrees below the horizon
	double Dist = 640.0;     // metres from the look-at point
	double Fov = 15.0;       // horizontal field of view, degrees (the long lens)
	double Blur = 1.0;       // tilt-shift strength; 1 = the gentle gameplay amount
	double FocusM = 0.0;     // distance of the sharp band from the lens, metres; 0 = on the look-at point
	double Clearance = -1.0; // least height above the ground, metres; negative = the player camera's (cam.clearance)
};

/**
 * The player's eye. Two ways to drive it:
 *  - the player: mouse and keyboard move a target pose, the view eases toward it;
 *  - the director (or any other system): SetDirected() places the view exactly, each frame.
 * Both end in the same ApplyPose(), which keeps the camera above the ground, focuses the
 * tilt-shift on the look-at point and tells the sky how far away the subject is.
 *
 * SetFollow() makes either mode keep its look-at point on a moving subject (a train).
 */
UCLASS()
class WAYBILL_API AWbCameraPawn : public APawn
{
	GENERATED_BODY()

public:
	AWbCameraPawn();
	static AWbCameraPawn* Get(const UObject* WorldContext);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Place the view exactly this frame (director). Stays directed until ReleaseDirected(). */
	void SetDirected(const FWbCamPose& Pose, bool bCut);
	void ReleaseDirected();
	/** Move the player camera's target; the view eases there (also what input does). */
	void SetTarget(const FWbCamPose& Pose) { Target = Pose; }
	const FWbCamPose& GetPose() const { return Current; }
	const FWbCamPose& GetTarget() const { return Target; }
	static FWbCamPose DefaultPose();

	/**
	 * Follow something: the function returns its position in map metres each frame (false = lost;
	 * the camera stays where it is). Works with the player camera and with the director. Null stops.
	 */
	void SetFollow(TFunction<bool(FVector&)> InFollow, double LiftM = 1.5) { Follow = MoveTemp(InFollow); FollowLift = LiftM; }
	bool IsFollowing() const { return bool(Follow); }

	/** Ground height in metres at a map position; set by the terrain. */
	static TFunction<double(double X, double Y)> GroundHeight;
	/**
	 * rail (building): the map the camera is over, set while the world is built: how far it may pan (the map's
	 * size, metres) and where it starts (the map's largest town; none: tune cam.default.x / y, Hollowbrook's).
	 * Tune map.size_m and cam.default.* still win when they are set.
	 */
	static inline double MapSizeM = 512.0;
	// >>> ui (interface engineer): the player's camera keys (Settings, Controls). Index: 0 forward, 1 back, 2 left, 3 right,
	// 4 turn left, 5 turn right, 6 tilt up, 7 tilt down, 8 zoom in, 9 zoom out, 10 default view. Unset: the defaults. The arrows stay.
	static inline TFunction<FKey(int32 Index, const FKey& Default)> KeyFor;
	// <<< ui
	static inline bool bHaveStartLook = false;
	static inline FVector2D StartLook = FVector2D(296.0, 150.0);

private:
	void ReadInput(float DeltaTime);
	void ClampTarget();
	void ApplyPose(const FWbCamPose& Pose, float DeltaTime);

	UPROPERTY() TObjectPtr<UCameraComponent> Camera;

	FWbCamPose Target, Current;
	// Engine A (night 3): the interface's demand map: the camera over the whole map looking down, the player's view kept to go back to.
	bool bMapView = false;
	FWbCamPose BeforeMap;
	bool bDirected = false;
	bool bCutPending = false;
	double SmoothLookZ = 0.0;
	TFunction<bool(FVector&)> Follow;
	double FollowLift = 1.5;
	bool bHaveLookZ = false;
};
