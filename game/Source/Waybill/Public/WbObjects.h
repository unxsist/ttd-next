// Everything that stands on the land: buildings, trees, hedges, props.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Dom/JsonObject.h"
#include "WbMapData.h"
#include "WbObjects.generated.h"

class UInstancedStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMeshComponent;
struct FWbCutaway;
class UStaticMesh;
class AWbTerrain;

/** One thing to place. Positions are map metres; Z < -1e8 means "on the ground". */
struct FWbPlacement
{
	FName Asset;
	FVector Pos = FVector(0, 0, -1e9);
	float Bearing = 180.0f;
	float Scale = 1.0f;
	uint32 Seed = 0;
	uint8 FootW = 0, FootH = 0;
	bool bOnWater = false;
	float Lift = 0.0f;              // metres above the ground it stands on (a vehicle on its rails, a trunk on a platform)
	float Age = -1.0f, Soot = -1.0f;    // weathering, when the placer knows better than the kind's own range (WbWeather.h)
	uint32 SimId = 0;               // rail (chunks): the simulation's object id + 1 (FWbMapObject::SimId), 0 none
};

/**
 * Draws placements as instanced static meshes: one hierarchical instanced component per mesh,
 * however many copies there are. Per-instance custom data reaches the materials:
 *   0  random 0..1     which autumn colour a tree takes, when it drops its leaves
 *   1  shade           a brightness multiplier around 1, so no two neighbours match
 *   2..6               the track bend (the railway's masters); straight here
 *   7..10              weathering: age, damp, soot, seed (WbWeather.h), drawn from where the thing stands
 *
 * An asset's "foliage" and "blossom" parts are instanced alongside it, so the season can tint,
 * thin and hide them (bare trees cost nothing in winter). Its moving parts (rotors, later wheels
 * and rods) become separate components listed in MovingParts, each with its pivot and axis: the
 * place to drive them from.
 *
 * Objects whose asset does not exist yet are counted and, with -markers, drawn as plain boxes.
 */
UCLASS()
class WAYBILL_API AWbObjects : public AActor
{
	GENERATED_BODY()

public:
	struct FMovingPart
	{
		TObjectPtr<UStaticMeshComponent> Component;
		FString Kind;
		FVector AxisUE = FVector::UpVector;
		FRotator BaseRotation = FRotator::ZeroRotator;
		TSharedPtr<FJsonObject> Json;
		FName Owner;
		double Phase = 0.0;
		// A rotor whose sidecar gives it set angles (rest_deg: signal arm, point lever, gate leaf) is
		// posed, never spun. One with a clear_deg as well is a signal: FWbLineside::DriveMapSignals
		// sets Target from the trains; the others rest. Angles are degrees about the axis in the
		// asset's own (Blender's, right-handed) sense, 0 = as modelled.
		bool bPosed = false, bSignal = false, bVane = false;
		// rail (industries): a colliery's sheave (a rotor with "spin" in its sidecar) turns only while the engine winds,
		// one way and then the other, the two wheels of a headframe opposite ways (Spin +1 or -1).
		bool bWinding = false;
		double Spin = 1.0, WindRadius = 1.5;
		double RestDeg = 0.0, ClearDeg = 0.0;
		double Angle = 0.0, Rate = 0.0, Target = 0.0;
		bool bApplied = false;
		FTransform Parent = FTransform::Identity;   // the placement
		FVector PivotUE = FVector::ZeroVector;      // the pivot in the space
		FVector PosM = FVector::ZeroVector;         // the position, map metres
		FVector FrontM = FVector(0, -1, 0);         // the way the front faces, map space
		uint32 SimId = 0;                           // rail (chunks): the (FWbPlacement::SimId)
	};

	AWbObjects();
	static AWbObjects* Get(const UObject* WorldContext);

	void Build(const TArray<FWbPlacement>& Placements, const AWbTerrain* Terrain);
	static TArray<FWbPlacement> FromMap(const FWbMapData& Map);
	/**
	 * Trees for the land beyond the map edge, from the backdrop's cover: woods where it says
	 * forest, a tree here and there in the fields. Presentation only (the simulation knows
	 * nothing out there), deterministic, and only as far as a camera can make them out.
	 */
	static void AddBackdropTrees(const FWbMapData& Map, TArray<FWbPlacement>& InOut);

	virtual void Tick(float DeltaTime) override;

	TArray<FMovingPart>& GetMovingParts() { return MovingParts; }
	/** rail (industries): the works standing here (map metres, their placement) do not wind: they have made nothing lately. */
	void SetIdleAt(const TArray<FVector2D>& PosM) { IdleAt = PosM; }
	/** rail (industries): how hard the winding engine of the works nearest a place works now, 0..1 (0: none within 40 m). */
	float WindingNear(const FVector2D& PosM) const;

	/**
	 * rail (building): takes out of sight every instance (an object with its leaves and its collar) inside
	 * the rectangle for which Pred says so: the asset id, where it stands (map metres) and the
	 * compass bearing its front faces. Track laid through a hedge or under a tree clears them: the
	 * simulation does not (objects that block nothing are ignored when track is laid). Returns how many.
	 */
	int32 HideWhere(const FBox2D& AreaM, TFunctionRef<bool(FName Asset, const FVector2D& PosM, float Bearing)> Pred);
	/**
	 * rail (building): the land moved inside the rectangle (the terraform tool): whatever stands on the ground there
	 * (not what the map gave a height of its own, not what floats) is lifted or lowered to the ground as it is now.
	 */
	int32 Reseat(const FBox2D& AreaM, TFunctionRef<double(double X, double Y)> GroundAt);
	/**
	 * rail (chunks): the simulation built and took down objects (FWbSimBridge::DiffObjects): a town's new house appears,
	 * the hedge and the trees it took the place of go. Removed ones are found by their SimId round where they stood.
	 */
	void ApplyChanges(const TArray<FWbMapObject>& Added, const TArray<FWbMapObject>& Removed, const AWbTerrain* Terrain);
	static FWbPlacement FromMapObject(const FWbMapObject& O);
	/** rail (the decades): the imported building that stands in for a type without art (its footprint W x H tiles). */
	static FName StandInBuilding(FName Id, uint8 W, uint8 H);

	/**
	 * The gallery: every imported asset (or those whose id starts with Filter) in rows on grass,
	 * each with a 1.7 m figure, and a shot list that visits them one by one.
	 */
	static TArray<FWbPlacement> Gallery(const FString& Filter, FString& OutShotList);

	/**
	 * see (the cutaway, WbCutaway.cpp): buildings that hide the streets round the pointer while a tool is in hand (or
	 * always: tune see.mode), round the plan in hand, or every building in view (see.all, the J key) sink to their
	 * ground floor and come back when the pointer moves on. Called every frame from Tick. How many are cut now.
	 */
	void UpdateCutaway(float DeltaTime);
	int32 CutawayCount() const;

private:
	// perf (night 5): the instanced components by mesh and square (objects.cell_m); AllComponents holds them for the GC
	using FWbObjKey = TPair<UStaticMesh*, FIntPoint>;
	TMap<FWbObjKey, UInstancedStaticMeshComponent*> Components;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> AllComponents;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> LeafComponents;   // hidden when the trees are bare
	int32 LeafShownKey = -1;   // perf (night 5): the leaf/blossom state and count the loop above last applied
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> PartComponents;
	TArray<FMovingPart> MovingParts;
	// rail (building): where every instance is, by 32 m cell, for HideWhere
	struct FPlaced { TWeakObjectPtr<UInstancedStaticMeshComponent> Component; int32 Index = 0; FVector2D Pos = FVector2D::ZeroVector; float Bearing = 0.0f; FName Owner; bool bHidden = false; float Ground = -1e9f; uint32 SimId = 0;
		float Z = 0.0f, Top = 0.0f, Radius = 0.0f;   // see: the origin's height, the top of the mesh and its half-diagonal across (map metres)
		bool bCut = false; };                         // see: drawn by the cutaway's layer for now (its slot here is out of sight)
	static void Measure(FPlaced& Ref, const UStaticMesh* Mesh, const FTransform& Xf);   // see: Z, Top, Radius
	friend struct FWbCutaway;
	TSharedPtr<FWbCutaway> Cutaway;   // see (WbCutaway.cpp)
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> CutComponents;   // see: the cutaway's layer, one per mesh
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> CutMaterials;              // see: its masters and their per-slot copies
	TMap<FIntPoint, TArray<FPlaced>> PlacedByCell;
	bool bLeavesShown = true;
	double Clock = 0.0;
	TArray<FVector2D> IdleAt;   // rail (industries)
	TSet<FName> LoggedStandIns;   // rail (the decades)
};
