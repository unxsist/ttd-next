// The water of a weir.
//
// The art builds the stones (weir_a and its two ends: docs/art/asset-contract.md); the map places
// them with the crest on a tile line where the river's level steps; the water is the engine's:
//
//   above    the pool is the river's own surface, flat right up to the crest. Near the lip the wind's
//            riffles die away and it lies dark and smooth, drawn toward the edge;
//   the fall a sheet of its own: glassy over the crest stones, breaking white on each step, plunging
//            into the lower water at the last (FWbWeirWater builds it from the sidecar's numbers);
//   below    the river's surface again: boiling white at the foot, then foam that streaks away
//            downstream, breaks into patches and is gone in twenty metres.
//
// One material draws all three (M_Water, Tools/Editor/wb_ground.py): the river's own colour, depth
// and reflections; the sheet is an instance of it told that it is a sheet. Everything that moves is
// driven by the game's clock, so the water stops when the game is paused.
#pragma once

#include "CoreMinimal.h"
#include "WbRailAssets.h"

class AActor;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
struct FWbPlacement;

/** What a weir piece's sidecar says about its water (the block "water"), in asset space: crest along X, the fall toward -Y. */
struct WAYBILL_API FWbWeirPiece
{
	bool bValid = false;
	double Upper = 0.0, Lower = -1.0;        // the two water levels, relative to the origin
	double CrestBack = 0.5, CrestLip = -0.5; // y of the crest's upstream edge and of the lip the water leaves
	double FootY = -2.18;                    // y where the face ends: the toe of a glacis, or where the last step meets the lower water
	// The face the water runs down, from the lip to the toe. A glacis ("toe_y" in the block): it starts a step
	// below the sill, is dished, and its toe lies under the lower water. Otherwise a straight fall to the lower water.
	bool bGlacis = false;
	double LipZ = -0.03, ToeZ = -1.0, Dish = 0.0;
	double ApronEndY = -5.5;                 // y where the stones under the lower water end
	double RunA = -4.0, RunB = 4.0;          // the stretch of x the water runs over (an end piece stops at its wing wall or sluice)
	double BodyA = -4.0, BodyB = 4.0;        // the stretch of x that needs the bed lowered under it

	static FWbWeirPiece Of(FName Asset);
};

class WAYBILL_API FWbWeirWater
{
public:
	/** A weir piece as the map places it: its asset and where it stands (origin on the crest at the upper water). */
	struct FPlaced
	{
		FName Asset;
		FWbRailFrame Frame;
	};

	/** Builds the falling sheet over every run of weir pieces and remembers where the weirs are for the river's material. */
	void Build(AActor* Owner, const TArray<FPlaced>& Pieces);
	/** Every frame: the game's clock and the weir's place to the river's material and the sheet's. */
	void Update(const UObject* WorldContext, double GameSeconds);
	int32 NumRuns() const { return Runs.Num(); }

private:
	struct FRun
	{
		FVector A = FVector::ZeroVector, B = FVector::ZeroVector;   // the ends of the crest line the water runs over, at the upper water. Map metres
		FVector Down = FVector(1, 0, 0);                            // downstream, unit
		double Upper = 0.0, Lower = 0.0;                            // water levels, metres
		double Back = -0.47, Lip = 0.5, Foot = 2.18;                // metres downstream of the crest line: the sill's back edge, the lip, where the fall meets the lower water
		double Toe = 2.18;                                          // where the face ends (under the lower water on a glacis)
		double LipZ = -0.03, ToeZ = -1.0, Dish = 0.0;               // the face, relative to the upper water (FWbWeirPiece)
		bool bGlacis = false;
		double Start = 0.0;                                         // the tile line where the river's level steps
	};
	void ApplyTo(UMaterialInstanceDynamic* Material, double GameSeconds, bool bSheet) const;

	TArray<FRun> Runs;
	TWeakObjectPtr<UStaticMeshComponent> Sheet;
	TWeakObjectPtr<UMaterialInstanceDynamic> SheetMaterial;
};
