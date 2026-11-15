// Steam and smoke: the exhaust of every engine near the camera, and chimney smoke for buildings.
//
// A small particle system of its own (docs/spikes/02-track.md says why it is not Niagara):
// puffs are simulated on the game thread and drawn as camera-facing quads in ONE mesh, sorted
// back to front every frame, so there is no sorting flicker.
//
// The look pass (docs/look.md, "Steam") changed what a puff is:
//  - Its picture is a frame of a volumetric render (art/blender/look/steam_puffs.py): a rolling
//    billow of real scattering volume, rendered once lit from each of six sides. The material
//    (M_WbLookSteam) mixes those six by where the sun stands relative to the quad, so a plume has
//    a bright lit side, a darker core and light glowing through its thin edges when the sun is
//    behind it. Sixteen frames per sequence carry a puff from a tight knot to a torn wisp.
//  - It moves in a turbulent, sheared wind, spreads as the square root of its age and thins as it
//    spreads (the same water in more air), instead of growing and fading on a fixed curve.
//  - Every exhaust beat differs in strength, lean and make-up; a working engine throws grey-brown
//    coal smoke with its steam; glands and the safety valve leak; house smoke rises, meets still
//    air and lies in a layer.
//  - A second, unseen mesh of sun-facing quads casts the plume's shadow on the train and the land.
#pragma once

#include "CoreMinimal.h"
#include "WbRailAssets.h"
#include "WbTrainRender.h"

class AActor;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;

class WAYBILL_API FWbSteam
{
public:
	void Init(AActor* InOwner);
	/**
	 * Smoke from a chimney (anchors named chimney_*). Map metres. Returns a handle. Kind (rail (industries)): 0 a house's
	 * hearth, gentle, lying over the roofs; 1 a works' stack, heavy coal smoke that climbs high; 2 a steam vent (an
	 * engine's exhaust, a cooling tower), white, gone into the air within seconds.
	 */
	int32 AddChimney(const FVector& MapPos, float Strength = 1.0f, uint8 Kind = 0);
	/** rail (industries): how hard a chimney works now (0: it stands; a winding engine's exhaust follows its winding). */
	void SetChimneyStrength(int32 Handle, float Strength) { if (Chimneys.IsValidIndex(Handle)) { Chimneys[Handle].Strength = Strength; } }
	/** modes (engine C): a chimney that moves (a ship's funnel). Map metres. */
	void MoveChimney(int32 Handle, const FVector& MapPos) { if (Chimneys.IsValidIndex(Handle)) { Chimneys[Handle].Pos = MapPos; } }
	/** modes (engine C): every chimney inside a box (rail space) burns at this share: a struggling works smokes less, a closed one not at all. */
	void DampChimneysIn(const FBox2D& Area, float Damp) { for (FChimney& C : Chimneys) { if (Area.IsInside(FVector2D(C.Pos.X, C.Pos.Y))) { C.Damp = Damp; } } }
	/** A train's whistle sounded: a short plume from its whistle anchor. */
	void Whistle(uint32 TrainId) { WhistleTrains.Add(TrainId, 1.3f); }
	/** Engine A: the dust of track going down (or coming up) at a place: a few low, earth-brown puffs that spread and settle. */
	void Dust(const FVector& MapPos, float Strength = 1.0f);
	/** Forget every puff and every engine's rhythm (the film's director jumps in time: see AWbRailWorld::WarpToLap). */
	void Reset();

	/** Emits from the trains near the camera, moves every puff, and (unless told not to) rebuilds the meshes. */
	void Update(const FWbTrainRender& TrainRender, double DeltaSeconds, const FVector& CameraUE, const FVector& CameraRightUE, const FVector& CameraUpUE, const FVector& SunDirUE, float SunLux, bool bBuildMesh = true);

	int32 NumPuffs() const { return Puffs.Num(); }
	double GetUpdateMs() const { return UpdateMs; }

private:
	struct FPuff
	{
		FVector Pos = FVector::ZeroVector;   // map metres
		FVector Vel = FVector::ZeroVector;
		float Age = 0, Life = 1;
		float Size0 = 0.3f, Grow = 1.0f;     // metres across: Size0 + Grow * sqrt(Age)
		float Rot = 0, Spin = 0;
		float Dens = 1;                      // opacity while it is still its first size
		float Lift = 0, Drag = 1;
		float Turb = 1;                      // how hard the air tumbles it
		float BaseZ = 0;                     // height it was let out at
		float Ceiling = 0;                   // metres above BaseZ where it stops rising and lies (house smoke); 0 = none
		FLinearColor Tint = FLinearColor::White;   // white steam .. grey-brown coal smoke
		float Shadow = 1;                    // 1 lit .. 0 in the plume's own shade
		float Evaporate = 1;                 // steam vanishes into dry air; smoke only thins
		uint8 Seq = 0;                       // which of the baked sequences
		uint16 Group = 0;                    // puffs of one source shadow each other
		float Delay = 0;                     // rail (steam at speed): how far into its first frame it was let out, seconds
	};
	struct FEmitter     // per train
	{
		double LastBeat = 0.0;
		bool bHaveBeat = false;
		float IdleClock = 0, DrainClock = 0, ValveClock = 0, GlandClock = 0, StartGlow = 0;
		float BlastLeft = 0, BlastClock = 0, BlastEffort = 0, BlastSmoke = 0;   // the beat being exhausted right now
		FVector BlastLean = FVector::ZeroVector;
		double DrainUntilRolled = -1.0;
		bool bWasMoving = false;
		uint16 Group = 0;
		FVector LastLoco = FVector::ZeroVector;   // rail (steam at speed): where the engine stood last frame
		bool bHaveLoco = false;
	};
	struct FChimney { FVector Pos; float Strength; float Clock; uint16 Group; float Ceiling; uint8 Kind; float Damp = 1.0f; };

	FPuff& Spawn(uint16 Group, const FVector& Pos, const FVector& Vel, float Life, float Size0, float Grow, float Dens, float Lift, float Drag);
	void EmitTrain(const FWbTrainState& Train, const FWbRailFrame& Loco, FEmitter& E, float Dt);
	void BuildMeshes(const FVector& CameraUE, const FVector& CameraRightUE, const FVector& CameraUpUE, const FVector& SunDirUE);
	FVector Gust(const FVector& P) const;
	float Rand() { return Stream.FRand(); }
	float RandRange(float A, float B) { return Stream.FRandRange(A, B); }
	static float SizeOf(const FPuff& P);
	static float OpacityOf(const FPuff& P);

	AActor* Owner = nullptr;
	TWeakObjectPtr<UProceduralMeshComponent> Mesh;
	TWeakObjectPtr<UProceduralMeshComponent> ShadowMesh;
	TWeakObjectPtr<UMaterialInstanceDynamic> Material;
	TWeakObjectPtr<UMaterialInstanceDynamic> ShadowMaterial;
	TArray<FPuff> Puffs;
	TMap<uint32, FEmitter> Emitters;
	TMap<uint32, float> WhistleTrains;
	TArray<FChimney> Chimneys;
	FRandomStream Stream { 1905 };
	// rail (steam at speed): what the puffs let out this frame are spread over. A frame of game time can be long (the
	// game at nine times its speed): the puffs of one frame are let out at moments through it, each where the engine
	// was at that moment, and live only the rest of it. So the plume stays one trail at any speed.
	FVector SpawnShift = FVector::ZeroVector;   // how far the engine moved during this frame, map metres
	float SpawnDt = 0.0f;                      // the frame's game time
	uint16 NextGroup = 1;
	int32 Capacity = 0;
	int32 NumSequences = 4;
	bool bLegacyMaterial = false;      // the baked puffs are not there: the first look's material and its ball shading
	FVector Wind = FVector(1.1, 0.5, 0.0);
	double Clock = 0.0;
	double UpdateMs = 0.0;

	// mesh buffers, reused
	TArray<FVector> Vtx, ShadowVtx;
	TArray<FVector> Nrm;
	TArray<FVector2D> Uv0, Uv1, Uv2, Uv3;
	TArray<FLinearColor> Col;
	TArray<int32> Order;
	TArray<float> Depth;
};
