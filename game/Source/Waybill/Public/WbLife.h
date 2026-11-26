// What lives in the air (look-b, look pass 2): the engines' steam as sunlit puffs left behind in the world and carried
// downwind, their soft shadows on the ground, and thin wisps of low cloud drifting between the camera and the land when
// zoomed out. Drawing only: nothing here reads or changes the game's state beyond where the trains are.
//
// Everything is a camera-facing sprite from a GPT-image sheet (art/2d/look2/b_*, materials in art/unreal/look_assets.py),
// built here every frame into a procedural mesh sorted back to front. One wind for everything (tune wind.dir, wind.speed,
// wind.gust, shared with the plants); the numbers are tune keys steam.*, cloud.wisp_*, life.*.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbMotion.h"
#include "WbLife.generated.h"

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class AWbLand;
class UMaterialInterface;
class AWbCameraRig;

UCLASS()
class WAYBILL_API AWbLife : public AActor
{
	GENERATED_BODY()

public:
	AWbLife();
	/** The world's one AWbLife (spawned on first use). */
	static AWbLife* Get(UWorld* World);
	virtual void Tick(float Dt) override;

	/**
	 * One frame of steam: Chimneys are the chimney tops (world), Speeds the engines' speeds (cm/s), GroundZ the land's
	 * height (cm) at a world x, y. False when the sprite materials are missing (the caller draws its own steam).
	 */
	/** game-age 2b: engines (by the id given in Chimneys) whose steam is thin: a train out of coal, crawling. */
	static TSet<uint32> ThinSteam;
	/** Step 3: engines (by the id given in Chimneys) that blow a burst of steam until a time (FPlatformTime::Seconds()). */
	static TMap<uint32, double> Burst;
	bool Steam(float Dt, const TMap<uint32, FTransform>& Chimneys, const TMap<uint32, float>& Speeds, TFunctionRef<double(double, double)> GroundZ,
		const TArray<FVector>* Bodies = nullptr);
	// hero-3: Bodies are the drawn vehicles as pairs (middle at half height, half its length along it), so the steam
	// lying between the camera and a train thins out over it (steam.clear)

	/** Wind as a world velocity (cm/s) at the given height factor (1 near the ground). */
	static FVector WindVelocity(float Scale);

	struct FSprite { FVector P; float Size; float Spin; float Alpha; int32 Frame; FLinearColor Color; uint64 Key = 0; };     // s3b-sharp: Key, one creature

private:
	struct FPuff { FVector P, V; float Age, Life, Size, Grow, Spin, SpinRate; int32 Frame; float Col = 0.0f;   // Col (art-rail): seconds it rises as a column
		// hero-3: the puff's own air (drag to the wind, share of the wind, lift it eases to and how fast, its strength and fade);
		// Kind 0 a beat or the old puffs, 1 the standing column, 2 the safety valve, 3 the cylinder cocks
		float Drag = 1.1f, WindK = 1.0f, Buoy = 40.0f, Kz = 1.6f, AlphaK = 1.0f, FadePow = 1.5f; uint8 Kind = 0; };
	struct FEngine { float Run = 0.0f; float Idle = 0.0f; float Valve = 0.0f; float Stood = 0.0f; float StartRun = 1e9f; float Cocks = 0.0f; };

	bool View(FVector& Eye, FVector& Fwd, FVector& Right, FVector& Up) const;
	/** Quads facing the camera, back to front; Grid > 1 splits each into Grid x Grid cells (per-vertex fades).
	 *  Round > 0 (hero): the normals bulge out towards the rim like a ball's, so the sun lights one side and leaves the other in shade. */
	void Build(UProceduralMeshComponent* C, UMaterialInterface* M, TArray<FSprite>& S, const FVector& Eye, const FVector& Right, const FVector& Up, int32 Grid,
		TFunctionRef<float(const FVector&)> VertexFade, float Round = 0.0f);
	/** Flat quads on the ground (the steam's shadow). */
	void BuildFlat(UProceduralMeshComponent* C, UMaterialInterface* M, const TArray<FSprite>& S);
	void Wisps(float Dt);
	/** Now and then a small flock of gulls crosses the view, flapping and gliding, with real shadows. */
	void Birds(float Dt);
	double Ground(double X, double Y) const;
	/** Close to the ground: butterflies fluttering round their spots, leaves carried on the gusts. */
	void Small(float Dt);
	/** s3b-sharp: butterflies and leaves, one small component each with its quad fixed and the component moved, so the
	 *  renderer writes their motion vectors (as one mesh rebuilt every frame they had none, and TSR smeared them behind a
	 *  passing wagon). fix.small_motion 0: the one rebuilt mesh, as before. */
	void PlaceSmall(const TArray<FSprite>& S);
	struct FSmallOne { int32 Ix = INDEX_NONE; int32 Frame = -1; uint8 A = 0; float Size = 0.0f; bool bSeen = false; };
	TMap<uint64, FSmallOne> SmallOnes;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> SmallPool;
	TArray<int32> SmallFree;

	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> SteamMesh;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ShadowMesh;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> WispMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SteamMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ShadowMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WispMat;
	UPROPERTY(Transient) TObjectPtr<AWbCameraRig> Rig;
	UPROPERTY(Transient) TObjectPtr<AWbLand> Land;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> BirdMesh;
	FWbMotion BirdMotion;     // fix-2a: last frame's transforms (motion vectors)
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> SmallMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SmallMat;
	struct FLeaf { FVector P, V; float Age, Life, Spin, SpinRate; int32 Frame; uint32 Id = 0; };
	uint32 LeafSerial = 0;     // s3b-sharp
	TArray<FLeaf> Leaves;
	float LeafDebt = 0.0f;

	struct FFlock { FVector Start = FVector::ZeroVector; FVector Dir = FVector::ForwardVector; double T0 = 0.0, Length = 0.0; float Speed = 1000.0f; int32 Count = 0; int32 Seed = 0; bool bActive = false; };
	FFlock Flock;
	double NextFlock = 8.0;

	TArray<FPuff> Puffs;
	TMap<uint32, FEngine> Engines;
	FRandomStream Rng{ 1907 };
	double Clock = 0.0;
};
