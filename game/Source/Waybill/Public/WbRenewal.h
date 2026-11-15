// Renewal you can watch (docs/art/eras.md 6.1): a building replaced in stages on its footprint.
//
//   0 fenced      a hoarding round the plot, scaffolding up the old building
//   1 demolished  the old building gone, a heap of rubble that is carted away
//   2 cleared     trodden ground and puddles inside the hoarding
//   3 footings    the new building's foundations (a slab)
//   4, 5 rising   a frame going up storey by storey to the new building's height, a crane at the corner, its jib slewing
//   6 finishing   the new building in scaffolding
//   7 done        hoarding, scaffolding and crane gone
//
// The simulation's building sites drive it (MapSnapshot::sites, docs/core/api.md 17.5): its stages scaffold, demolish,
// cleared and frame are drawn as 0, 1, 2-3 and 4-6 above, each by its progress between the ticks; the old building is
// taken away and the new one put up by the objects (FWbSimBridge::DiffObjects), when the simulation does.
// A script can add more for a test: -renewalscript=<file>, lines
//   <game seconds> renew <x> <y> <old asset or -> <new asset> <tiles across> <tiles deep> [bearing]
// with every stage lasting renewal.stage_s game seconds (8 by default). The pieces are the renewal-site kit
// (docs/art/asset-contract.md, "Foundations and renewal sites"); each is a plain box until its art exists.
#pragma once

#include "CoreMinimal.h"

class AActor;
class AWbTerrain;
class UInstancedStaticMeshComponent;

class WAYBILL_API FWbRenewal
{
public:
	void Init(AActor* InOwner);
	/** Reads a script of renewals (see above). */
	void LoadScript(const FString& Path);
	/** A renewal begins now: the plot's middle (map metres), its size in tiles, the building to go and the one to come. */
	void Start(const FVector2D& Centre, int32 TilesX, int32 TilesY, FName Old, FName New, double Bearing, double GameSeconds);
	void Update(double GameSeconds, const AWbTerrain* Terrain);
	int32 NumSites() const { return Sites.Num() + CoreSites.Num(); }

	/** rail (chunks): one of the simulation's sites this frame, in the plot's terms. */
	struct FCoreSite
	{
		uint64 Key = 0;                 // town and site id
		FVector2D Centre = FVector2D::ZeroVector;   // the new building's centre, map metres
		int32 TilesX = 1, TilesY = 1;   // across its front and deep
		FName New;                      // what goes up (NAME_None: cleared and left)
		double Bearing = 180.0;         // the way its front faces
		double T = 0.0;                 // where it is on the timeline above (stage and fraction)
		bool bLate = false;             // the 1960 kit (else the 1900 one)
	};
	/** rail (chunks): the simulation's sites now (every frame; replaces the last list). */
	void SetCoreSites(TArray<FCoreSite>&& InSites);

private:
	struct FSite
	{
		FVector2D Centre = FVector2D::ZeroVector;
		int32 TilesX = 1, TilesY = 1;
		FName Old, New;
		double Bearing = 180.0;
		double Start = 0.0;
		double Height = 9.0;          // the new building's, metres
		bool bOldGone = false;
		int32 Stage = -1;
		int32 Look = -1;              // rail (chunks): -1 from the new building's year, 0 the 1900 kit, 1 the 1960 kit
	};
	struct FPiece { FName Kit; FTransform Xf; };
	void Lay(const FSite& Site, double T, double Ground, TArray<FPiece>& Out) const;

	AActor* Owner = nullptr;
	TArray<FSite> Sites;
	struct FScripted { double At = 0.0; FSite Site; };
	TArray<FScripted> Script;
	int32 ScriptNext = 0;
	// Drawing: one component per kit id (its art, or a stand-in box), filled again every frame (there are few sites).
	struct FDrawn { TWeakObjectPtr<UInstancedStaticMeshComponent> Component; TArray<FTransform> Xf; };
	TMap<FName, FDrawn> Drawn;
	double StageSeconds = 8.0;
	TArray<FCoreSite> CoreSites;     // rail (chunks)
	double Clock = 0.0;              // game seconds now: what moves on a site (the crane) moves by it
	double LaidAt = -1.0e9;          // perf-cpu: when the sites were last laid (a few times a second, not every frame)
	int32 LaidSites = -1;            // perf-cpu: how many there were then (a new or finished site lays them again at once)
	uint64 CoreSeen = 0;             // a digest of the sites and their stages, to log when they change
};
