// The camera (docs/steps/1a section 10): fixed tilt, free rotation, zoom from about 12 tiles across to the whole map.
// Right-drag grabs the ground and pans, the wheel zooms at the pointer, arrows and WASD pan, Q and E turn 45 degrees,
// middle-drag turns freely. The projection is worked out here as the renderer will draw this frame, so a pointer
// is mapped to the ground without a frame's lag.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbCamera.generated.h"

class UCameraComponent;

/** Where the camera looks: the ground point in the middle of the screen, the turn, the distance. */
struct FWbView
{
	FVector Focus = FVector::ZeroVector;   // Unreal units, on the ground
	double Yaw = 45.0;                      // degrees; the view looks along this compass of Unreal yaw
	double Dist = 100000.0;                 // Unreal units from the focus
	double Pitch = -38.0;                   // fixed tilt
	double Fov = 18.0;                      // horizontal, degrees
};

UCLASS()
class WAYBILL_API AWbCameraRig : public AActor
{
	GENERATED_BODY()

public:
	AWbCameraRig();

	/** The map's size in tiles (for limits). */
	void SetMap(int32 W, int32 H);
	/** Places the view at once (no easing). */
	void Place(const FVector2D& FocusTiles, double Yaw, double TilesAcross);
	/** n5-sharp: Follow, called every frame after the trains are placed with the engine where it is drawn this frame:
	 *  the view keeps it exactly where it is on the screen (the step from where the view was eases away), so a moving
	 *  train does not swing against the screen with every uneven frame. */
	void Follow(const FVector& World, float Dt);
	/** Per frame: eases toward the target, follows the ground height, keeps the anchored point under the pointer. */
	void TickRig(float Dt, const FVector2f& ViewPx, TFunctionRef<double(double, double)> GroundZ);

	// ---- input ----
	void BeginGrab(const FVector2f& Px);
	void Grab(const FVector2f& Px);
	void EndGrab() { bGrab = false; }
	void BeginTurn(const FVector2f& Px) { bTurn = true; TurnFrom = Px.X; }
	void Turn(const FVector2f& Px);
	void EndTurn() { bTurn = false; }
	void ZoomAt(float Steps, const FVector2f& Px);
	void TurnStep(int32 Dir);
	/** Keyboard pan: Dir in screen terms (x right, y up), per second. */
	void PanKeys(const FVector2D& Dir, float Dt);

	// ---- projection ----
	/** The ray through a pixel of the viewport (device pixels) for the view as it is now. */
	void Ray(const FVector2f& Px, FVector& OutOrigin, FVector& OutDir) const;
	/** Where a world point lands on the screen; false behind the camera. */
	bool Project(const FVector& World, FVector2f& OutPx) const;
	const FWbView& GetView() const { return Cur; }
	FWbView& Target() { return Tgt; }
	/** Tiles across the screen at the current zoom. */
	double TilesAcross() const;
	FVector2f GetViewSize() const { return ViewSize; }

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

private:
	void Apply();
	FVector Eye(const FWbView& V) const;
	FRotator Rot(const FWbView& V) const;
	bool GroundAt(const FWbView& V, const FVector2f& Px, double PlaneZ, FVector& Out) const;
	void Clamp(FWbView& V) const;
	double MinDist() const;
	double MaxDist() const;

	FWbView Cur, Tgt;
	FVector2D FollowOff = FVector2D::ZeroVector;     // n5-sharp: the focus less the followed engine, easing to 0
	uint64 FollowFrame = 0;
	FVector2f ViewSize = FVector2f(1920.0f, 1080.0f);
	int32 MapW = 128, MapH = 128;
	bool bGrab = false;
	FVector GrabPoint = FVector::ZeroVector;
	FVector2f GrabPx = FVector2f::ZeroVector;
	bool bTurn = false;
	float TurnFrom = 0.0f;
	// zoom anchored at the pointer
	bool bAnchor = false;
	FVector AnchorPoint = FVector::ZeroVector;
	FVector2f AnchorPx = FVector2f::ZeroVector;
	double GroundZ = 0.0;
};
