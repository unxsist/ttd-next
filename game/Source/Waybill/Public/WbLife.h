// Ambient life: the people, animals and birds of the map, alive.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbLifeRender.h"
#include "WbLife.generated.h"

struct FWbPlacement;
class AWbTerrain;
class FWbSimBridge;

/**
 * Presentation only. The simulation knows nothing of it and it never touches game state: it reads the
 * map (who was placed where, the ground, the roads, the fences, the water, the track, the platforms)
 * and the trains of the frame, and from those alone gives everybody something to do.
 *
 * Time is the game's: the life runs in steps of one simulation tick (1/30 s of game time) counted off
 * the bridge's clock, so it pauses and speeds up with the game, and what anybody does is a function of
 * the map's seed and that clock: a film shot repeats. Between steps the picture is interpolated, like
 * the trains.
 *
 * How it comes to own a figure: AWbObjects::Build offers every placement to Claim() before drawing it.
 * A person, animal or bird whose asset carries vertex animation (a "vat" block in its sidecar) is taken
 * and drawn here; one without stays a plain placed mesh, standing where the map put it.
 *
 * Command line: -nolife (everything stays placed and still), -lifetest=<asset id> (every person is
 * drawn with that asset: the pipeline fixture, before the artist's figures exist).
 * Tuning: life.* keys (FWbTune).
 */
UCLASS()
class WAYBILL_API AWbLife : public AActor
{
	GENERATED_BODY()

public:
	AWbLife();
	static AWbLife* Get(const UObject* WorldContext);

	/** True when the life system draws this placement from now on (the caller must not). GroundZ: metres. */
	bool Claim(const FWbPlacement& Placement, double GroundZ);
	/** Everything is placed, the railway is built: work out who does what. Review: the asset gallery (every clip in turn). */
	void Begin(const AWbTerrain* Terrain, FWbSimBridge* Bridge, bool bReview);

	virtual void Tick(float DeltaTime) override;

	struct FStats { int32 Agents = 0, Moving = 0, Hidden = 0; double StepMs = 0.0, DrawMs = 0.0, PushMs = 0.0; int32 Steps = 0; };
	const FStats& GetStats() const { return Stats; }

private:
	/** Where and how something is, at one step. */
	struct FState
	{
		FVector2D Pos = FVector2D::ZeroVector;   // map metres
		double Z = 0.0;                          // metres, what it stands on (or flies at)
		double Yaw = 0.0;                        // radians, compass: 0 = facing north, clockwise
		FWbLifeAnim Anim;
		bool bHidden = false;
	};

	struct FAgent
	{
		int32 Kind = -1, Slot = -1;
		uint32 Seed = 0, Rng = 1;
		float Scale = 1.0f;
		bool bOnWater = false;
		FVector2D Home = FVector2D::ZeroVector;
		double HomeYaw = 0.0;
		FState Now, Was;
		// review (the gallery): every clip in turn
		int32 ReviewClip = 0;
		double ReviewLeft = 0.0;
		double Speed = 0.0;
	};

	void Step(double Dt);
	void StepReview(FAgent& A, double Dt);
	void Draw(double Alpha, bool bCut);
	double SurfaceZ(const FVector2D& Pos, bool bOnWater) const;
	static float Rand01(uint32& Rng);

	FWbLifeRender Render;
	TArray<FAgent> Agents;
	const AWbTerrain* Terrain = nullptr;
	FWbSimBridge* Bridge = nullptr;
	FName TestAsset;
	bool bOff = false, bReview = false, bBegun = false;

	double Clock = 0.0;          // game seconds
	int64 StepsDone = 0;
	FStats Stats;
	double LogClock = 0.0, SumStep = 0.0, SumDraw = 0.0, SumPush = 0.0;
	int32 LogFrames = 0;
};
