// Step 2a: the first chain in the world (the notes of step 2a-first-chain section 3, art names in the notes of step 2a-assets).
// Drawing only, from FWbChain's views (WbChain.h): woodcutters' camps and sawmills with their piles growing and
// shrinking with the counts, goods waiting on station platforms, a working sawmill's smoke, the Works tool's ghost and
// the reach it would have, a settle and a puff when a works lands, and a small event when a research node opens.
// Wagon loads are drawn by AWbTrains (WbTrains.cpp, marked "2a").
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbChainDraw.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UNiagaraComponent;
class UNiagaraSystem;
class UProceduralMeshComponent;
class UStaticMesh;
class UWbGame;

UCLASS()
class WAYBILL_API AWbChainDraw : public AActor
{
	GENERATED_BODY()

public:
	AWbChainDraw();
	void Init(UWbGame* InGame);
	/** Every frame after the chain's views are filled. */
	void TickDraw(float Dt);
	void Reset();
	/** The Works tool's ghost: a works of a kind on a footprint (tiles, Min inclusive), turned (0..3), fine or refused;
	 *  the reach it would have is outlined. bShow false hides it. */
	void ShowGhost(bool bShow, int32 Kind = 0, FIntRect Tiles = FIntRect(), int32 Turn = 0, bool bOk = true);
	/** n5-first: the guide's ghost of a works where it fits (a sawmill beside a train's station): drawn like the Works
	 *  tool's ghost, in the guide's teal, until it is built or the step moves on. bShow false hides it. */
	void ShowSuggest(bool bShow, int32 Kind = 1, FIntRect Tiles = FIntRect(), int32 Turn = 0);
	/** The mesh of a chain part: the art's (the notes of step 2a-assets) or a stand-in of the right size built here. */
	static UStaticMesh* PartMesh(UWbGame* Game, FName Name);
	/** The reach of a works or a station being placed: a thin outline round every tile within kReach of Area (tiles,
	 *  Min inclusive) and a faint wash over them, laid on the land. bShow false hides it. Only while placing. */
	void ShowReach(bool bShow, FIntRect Area = FIntRect());
	/** (a station's flash after it is built does not count: only the reach of something being placed) */
	bool IsReachShown() const;
	/** step 3 round 2: a station just built: its reach shows for a moment (red: it misses what the guide meant). */
	void FlashReach(FIntRect Area, bool bRed);
	FIntRect FlashArea = FIntRect(0, 0, 0, 0);
	double FlashUntil = -1e9;
	bool bFlashRed = false;
	bool bReachRed = false;     // the reach drawn in red now
	/** The area whose reach is shown (a station's platforms or a works' footprint being placed). */
	FIntRect ReachArea = FIntRect(0, 0, 0, 0);
	/** ~23:45: the world beyond the map's last tiles (its meadow, woods' colour and sea carried on into the haze): built
	 *  once per map, no rules, nothing can be built there. */
	void BuildSurround();
	bool bSurroundDirty = true;
	/** Transform of a footprint's centre on the land, turned by Turn quarter turns (Unreal yaw). */
	FTransform SiteXf(const FIntRect& Tiles, int32 Turn) const;
	/** 2b: a puff of the build animation's dust (0), leaves (1) or crumbs (2) at a place (for the growing towns). */
	void Puff(const FVector& At, int32 Count, uint8 Type, float Scale = 1.0f);
	/** Times a works was seen landing (the settle) and nodes opened (the event): scripts check them. */
	int32 Landings = 0, NodeEvents = 0;
	/** 2b: the gate's event (the age is done: rings and sparks over the view and at every town and works), sources
	 *  that woke and towns that rose a tier, as seen (scripts check them). */
	int32 GateEvents = 0, WokeEvents = 0, TierEvents = 0;

private:
	UInstancedStaticMeshComponent* Comp(TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Set, FName Mesh, bool bGhost);
	void Fill(TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Set, const TMap<FName, TArray<FTransform>>& Batches, bool bGhost);
	void Smoke(const TArray<FVector>& Chimneys);
	void NodeEvent(float Dt);

	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> Sites;     // camps, works, piles, platform goods
	TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> Ghost;     // the Works tool
	TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> SuggestSet;     // n5-first: the guide's ghost
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SuggestMid;
	TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> SurroundSet;     // 2b: the woods carried on beyond the map's edge
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> AllComponents;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GhostMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RedMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ReachMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GlowMid;     // 2b: the ironworks' casting floor (slot wk_glow, parameter Glow)
	float GlowNow = 0.0f;
	float GlowNowK[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };     // step 3: ironworks, brickworks, steelworks; step 4a: the refinery, the cement works
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GlowMidK[5];
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> SmokeSystem;
	UPROPERTY(Transient) TArray<TObjectPtr<UNiagaraComponent>> SmokeFx;
	uint32 LastKey = 0;
	uint64 TurnSerialSeen = 0;      // step 3: the turn whose sources are coming in
	TSet<uint32> TurnLanded;        // ... and those that have landed
	TMap<uint32, double> LoopAt;    // step 3: per works, when its working sound is next asked for
	bool bGhostShown = false;
	/** Works seen last frame and when each one landed (the settle animation). */
	TMap<uint32, double> LandedAt;
	TSet<uint32> SeenWorks;
	bool bFirstFill = true;
	// the node event: a ring of light rising where the selected deed's place is, and a burst of leaves
	TMap<FName, double> NodeOpenSeen;
	double EventAt = -1e9;
	FVector EventPos = FVector::ZeroVector;
	// 2b: more rings at once (the gate, sources waking, a town's new tier): where, from when, how wide, how long
	struct FRing { FVector Pos = FVector::ZeroVector; double At = 0.0; float Scale = 1.0f; float Dur = 1.8f; bool bSparked = false; bool bLight = false; /* ui-alive: sparks only, no band */ };
	TArray<FRing> Rings;
	uint64 WorldSeqSeen = 0;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> EventComp;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ReachComp;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> SurroundComp;
	int32 EventSparks = 0;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ReachLineMid;
	FIntRect ReachShown = FIntRect(0, 0, 0, 0);
	uint64 ReachRev = 0;
	/** A material that never falls back to the engine's default (a checker): the ghost when it exists, else null. */
	UMaterialInterface* SafeGhost() const;
};
