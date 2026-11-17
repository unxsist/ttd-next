// Trains: every vehicle of the simulation snapshot drawn at display rate.
//
// One instanced component per mesh, no actor and no component per vehicle. Each frame every
// train is posed between two simulation ticks through wb::present (the core does the track
// following), and every body, bogie, wheelset and rod gets its transform from exact
// kinematics: wheels turn by distance rolled over their radius, so they never slide.
#pragma once

#include "CoreMinimal.h"
#include <memory>
#include "WbRailAssets.h"

#include "wb/api.h"

class AActor;
class FWbRailSim;
class UInstancedStaticMeshComponent;

/** What the rest of the presentation may want to know about a train this frame. */
struct FWbTrainState
{
	uint32 Id = 0;
	uint8 State = 0;              // wb::TrainState
	uint32 WreckLeft = 0;         // a wreck: ticks until it is cleared (1400 when it crashed)
	double Speed = 0.0;           // m/s
	double Accel = 0.0;           // m/s^2, smoothed
	double Rolled = 0.0;          // metres since it was placed
	double DriverRadius = 0.95;
	int32 FirstVehicle = 0;       // index into FWbTrainRender::GetBodies()
	int32 NumVehicles = 0;
	FName LocoAsset;
	bool bInShed = false;         // rail (depot doors): its engine (the first vehicle) is inside its depot's shed: no steam is seen
};

class WAYBILL_API FWbTrainRender
{
public:
	struct FStats
	{
		int32 Trains = 0, Vehicles = 0, Instances = 0, Components = 0;
		double PoseMs = 0.0, PushMs = 0.0;
	};

	void Init(AActor* InOwner, FWbRailSim* InSim);
	/** Poses and draws every train of the snapshot. Alpha: 0 = the previous tick, 1 = the snapshot's tick. */
	void Update(const wb::Snapshot& Snapshot, double Alpha, double DeltaSeconds);

	const TArray<FWbTrainState>& GetTrains() const { return Trains; }
	/** Body frames of all vehicles (asset space to map metres), train after train. */
	const TArray<FWbRailFrame>& GetBodies() const { return Bodies; }
	const FWbTrainState* FindTrain(uint32 Id) const;
	const FStats& GetStats() const { return Stats; }

	/** The sidecar asset id that draws a vehicle type of the core's roster. */
	static FName AssetOfVehicle(const wb::VehicleType& Type);

private:
	struct FPart
	{
		int32 Batch = 0;
		EWbRailPart Kind = EWbRailPart::Other;
		int32 Bogie = -1;            // index into the pose's bogies when the part rides on one
		bool bIsBogie = false;
		FVector At = FVector::ZeroVector;   // relative to the body, or to the bogie
		double Radius = 0.5, Crank = 0.0, Phase = 0.0, Rod = 1.0;
		// rail (the decades): a pantograph's arm or head: from its hinge (At), turned half round when it reaches the other
		// way, its own origin there and its turn about X (solved once: raised to the wire or folded).
		bool bFlip = false;
		FVector Offset = FVector::ZeroVector;
		double AngleX = 0.0;
		FVector OffsetDown = FVector::ZeroVector;   // a pantograph folded (Offset and AngleX: raised to the wire)
		double AngleXDown = 0.0;
		int8 PantoEnd = 0;           // a pantograph: 0 always up (a lone one), -1 / +1 the vehicle's end it stands at (up when that end trails)
		double Height = 1.0;         // a load (kind cargo): its own height, by which it sinks into the wagon as it empties
	};
	struct FKind
	{
		FName Asset;
		int32 BodyBatch = -1;
		TArray<int32> BodyBatches;   // the body and its variants (body_variants x colour variants), one picked per vehicle
		double DriverRadius = 0.5;
		double Capacity = 0.0;       // units the vehicle carries (its load's fill is load / capacity)
		TArray<FPart> Parts;
	};
	struct FBatch
	{
		FName Mesh;
		TArray<FTransform> Transforms;
		TArray<FTransform> Previous;     // last frame's, handed to the renderer for motion vectors
		TArray<float> Custom;            // per-instance custom data: the weathering of the vehicle each instance belongs to
		TMap<int32, FVector2f> Lamps;
		TArray<TPair<FName, FLinearColor>> Tints;   // a colour variant: slots painted in its colours    // body instances with lamps lit: head end, tail end (the art's Y: -1 front, +1 back; 0 off)
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		int32 Count = 0;
		TArray<TPair<int32, FTransform>> Hidden;   // rail (depot doors): slots drawn by the door layer this frame, where they really were
		// trains (night 5): a batch of vehicle bodies, drawn bent along the track (the car masters, car_materials.py): its
		// instances' whole custom data (CarFloats each: the weathering, the lamps, the bend), the bend written every frame.
		bool bBody = false;
		bool bBent = false;
		TArray<float> Car;
	};
	struct FBend { double Half = 0.0; double Theta[9] = {}; };   // trains (night 5): a body's bend (see BendTheta)
	struct FLayout     // where one train writes its instances
	{
		TArray<int32> Slots;         // one per part instance, in the order PoseOne produces them
		TArray<int32> SlotBatch;     // the batch of each slot
	};

	TMap<uint32, uint64> TrainSigs;   // per train: its consist (types and facings), to keep its previous transforms across a rebuild
	uint32 MotionId = 0; FVector MotionLast = FVector::ZeroVector; double MotionClock = 0.0, MotionDev = 0.0; int32 MotionFrames = 0, MotionStalls = 0, MotionJumps = 0;   // debug.motion_log
	int32 BatchOf(FName Mesh, const TArray<TPair<FName, FLinearColor>>& Tints = TArray<TPair<FName, FLinearColor>>(), int32 Look = 0);
	void SetLampRoles(class UInstancedStaticMeshComponent* C) const;
	/** The body and every part of one vehicle, posed: each instance handed to Out with its batch. */
	void PoseVehicle(const FKind& Kind, const wb::present::VehiclePose& Vp, const FWbRailFrame& Body, double RolledM, TFunctionRef<void(int32 Batch, const FTransform& Xf)> Out, int32 BodyBatch = -1, const FBend* Bend = nullptr) const;
	// ---- trains (night 5): bodies bent along the track (car_materials.py; the bend: wb::present::VehiclePose::bend) ----
	static constexpr int32 BendFirst = 14;   // custom floats 14: half the length, 15..22: the heading at eight points
	static constexpr int32 CarFloats = 23;
	static constexpr int32 ClipFirst = 23;   // the door layer: the door's cut, 23..25
	/** Heading turned (radians, + left) at Ahead metres ahead of the body's mid; the vertex shader's sum. */
	static double BendTheta(const FBend& B, double Ahead);
	/** The frame of the bent body's centre line at Ahead metres ahead of its mid (the body's own frame when unbent). */
	static FWbRailFrame BentAt(const FWbRailFrame& Body, const FBend& B, double Ahead);
	/** A frame in which Child(At) is the point of the bent body that a rigid body has at At (asset space, Y behind). */
	static FWbRailFrame BentParent(const FWbRailFrame& Body, const FBend& B, double AtY);
	/** Every slot of a body component drawn by the car master matching its own (false when they are not built). */
	bool BendMaterials(UInstancedStaticMeshComponent* C);
	UMaterialInterface* CarMaster(UMaterialInterface* M);
	/** The depot doors' master for a slot (M_AssetFade, or M_GlassFade / M_EmitFade for glass and lamps). */
	UMaterialInterface* DoorMaster(UMaterialInterface* M);
	TMap<FName, TObjectPtr<UMaterialInterface>> CarMasters;   // own master's name -> car master (null: not built)

	/** The body batch of vehicle V of a train: the kind's own, or one of its body_variants, the same for that wagon always. */
	int32 BodyBatchFor(const FKind& Kind, const wb::present::TrainView& View, int32 V) const;

	// ---- rail (depot doors): a vehicle passing a depot's door drives in behind it, or out of it ----
	// trains (night 5): it used to dissolve (a dither by where its middle was against the door: half the train a ghost,
	//). Now a vehicle reaching past the door is drawn whole by the door layer, a copy of the batches in
	// M_AssetFade (glass and lamps: M_GlassFade, M_EmitFade), cut off by a plane rail.door_cut_m inside the shed (custom
	// floats 23..25), where the roof and the walls hide the cut; a vehicle wholly past that plane is not drawn.
	struct FDoor { FVector2D At = FVector2D::ZeroVector; FVector2D In = FVector2D(1, 0); double Z = 0.0; uint32 Id = 0; };
	/** The door of DepotId (the door its train is in, leaving or bound for) that the vehicle at Centre is at, or null. */
	const FDoor* DoorAt(const FVector& Centre, double Length, uint32 DepotId) const;
	/** How far past the door's cut (metres along the door's inward direction) a vehicle's two ends are: nearer, further. */
	static void PastCut(const FDoor& D, const FVector& Front, const FVector& Rear, double& Near, double& Far);
	static constexpr int32 DoorFloats = ClipFirst + 3;
	struct FDoorBatch
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		TArray<FTransform> Xf, Prev;
		TArray<float> Custom;
		TArray<uint64> Keys;                // which part of which vehicle each instance is, for its previous place
		TMap<uint64, FTransform> LastXf;    // last frame's, by key
	};
	/** A train near a depot door (FGhost::bLive), or one the simulation has just taken in, running on along its last path. */
	struct FGhost
	{
		wb::present::TrainView View;
		std::shared_ptr<const wb::MapSnapshot> Map;
		double Alpha = 1.0;          // the frame's alpha when View was last drawn
		double Rolled = 0.0, Speed = 0.0;   // metres, and metres per real second (as drawn, at any game speed)
		double Ahead = 0.0, Age = 0.0;
	};
	void UpdateDoors(const wb::Snapshot& Snapshot, double Alpha, double DeltaSeconds);
	TArray<FDoor> Doors;
	TArray<FDoorBatch> DoorBatches;
	TObjectPtr<UMaterialInterface> FadeBase = nullptr;
	bool bFadeLooked = false;
	TArray<double> VehicleLength;     // per vehicle (as Bodies), metres
	TArray<FBend> VehicleBend;        // per vehicle (as Bodies): its bend this frame (zero: drawn rigid)
	TArray<uint8> VehicleOut;         // per vehicle: 1 the simulation has it on the map, 0 it is still inside its depot
	TMap<uint32, FGhost> Ghosts;
	TMap<uint32, FGhost> NearDoor;    // trains on the map near a door last frame: the ghost of one starts from it
	void BuildKinds(const wb::Content& Content);
	void Rebuild(const wb::Snapshot& Snapshot);
	void PoseOne(const wb::Snapshot& Snapshot, int32 TrainIndex, double Alpha);

	AActor* Owner = nullptr;
	FWbRailSim* Sim = nullptr;
	TArray<FKind> Kinds;             // by vehicle type index
	TArray<FBatch> Batches;
	TMap<FName, int32> BatchIndex;
	TArray<FLayout> Layouts;         // by train index in the snapshot
	TArray<FWbTrainState> Trains;
	TArray<FWbRailFrame> Bodies;
	TMap<uint32, double> LastSpeed;
	TMap<uint32, double> SmoothAccel;
	uint64 Signature = 0;
	bool bKindsBuilt = false;
	FStats Stats;
};
