// The build animation (docs/steps/1b section 8). Drawn on top of an instant build: the core has already changed when
// anything here moves, and a train may use new track at once. It works by difference: it keeps what is drawn on every
// tile (track parts, platforms, depots, trees, the corner heights) and every bridge and tunnel, and when tiles change
// (a build, a removal, undo, redo) it compares and animates what came and what went:
//   came:  each piece drops in and settles with a small overshoot (about 120 ms), one after another from where the
//          drag began, the whole ripple in at most about 350 ms; a depot lands a little heavier; a bridge grows from
//          both heads to the middle; tunnel mouths settle in; a small puff of dust where each lands.
//   went:  pieces shrink away quickly (about 150 ms) with a puff; trees that went drop a few leaves.
//   land:  a moved grid point eases to its new height (about 120 ms) with a few crumbs of soil.
// Undo and redo play the same, faster and in reverse order. The price rises from the pointer (FWbHud::AddFloat).
// Sound (step 5) hooks in at AWbBuildFx::Sound: one call per event.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbRail.h"
#include "WbBuildFx.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UWbGame;

/** What a sound would play for (step 5 hooks sounds here). */
enum class EWbFxSound : uint8 { PieceLand, DepotLand, StructureLand, PieceGone, LandMove, TreesCleared };

UCLASS()
class WAYBILL_API AWbBuildFx : public AActor
{
	GENERATED_BODY()

public:
	AWbBuildFx();
	void Init(UWbGame* InGame);
	/** A new map or a load: take the drawn state as it is, nothing animates. */
	void Reset();
	/** The next change's ripple: where it starts (map tiles), how fast (1 normal, more for undo and redo), and whether
	 *  it runs from the far end back (undo). Set before the change is drawn; used once. */
	void SetNext(const FVector2D& Origin, float Speed, bool bReverse) { NextOrigin = Origin; bHaveOrigin = true; NextSpeed = Speed; bNextReverse = bReverse; }
	/** Tiles changed in the core (before the rail and land redraw them): compare and start what moves. */
	void OnChanged(const TArray<FIntPoint>& Tiles);
	/** Every frame. */
	void TickFx(float Dt);
	/** How many things move now (scripts and the perf readout). */
	int32 NumMoving() const { return Items.Num(); }
	int32 NumStarted() const { return Started; }

	/** The land's easing offset (levels) at a grid point now; 0 when it is not moving. WbLand reads it while drawing. */
	static float LandEase(int32 X, int32 Y);

	/** Scripts: every frame advances the animation by exactly this many seconds (0: real time), to film it. */
	static float FixedStep;
	/** Seconds the animation has run since the start (logged with each script still). */
	static double Clock;

	/** The one place a sound per event will hook in (step 5). At: Unreal units. */
	static void Sound(EWbFxSound Event, const FVector& At);

private:
	struct FItem
	{
		FName Mesh;
		FTransform Xf;          // where it ends (came) or was (went)
		FVector Pivot;          // it scales about this (the tile's middle at track height)
		float Delay = 0.0f;     // seconds from the change
		float Dur = 0.12f;
		float Age = 0.0f;
		uint8 Kind = 0;         // 0 settle, 1 heavy settle (depot), 2 shrink away
		bool bPuffed = false;
		FIntPoint Tile = FIntPoint(-1, -1);   // the rail tile it hides bits of (or -1)
		uint8 Bits = 0;
		int32 Bridge = 0, Tunnel = 0;         // the structure it belongs to (hidden in the rail meanwhile)
		bool bWorld = false;    // sound-3 (2b): the world built it by itself (a town growing): quiet, placed, not the player's tap
	};
	struct FParticle { FVector P, V; float Age = 0, Life = 1, Size = 30; uint8 Type = 0; float Spin = 0; };
	struct FEase { float From = 0; float Age = 0; };

	void AddItems(const TArray<FWbPart>& Parts, uint8 Bits, const FIntPoint& Tile, uint8 Kind, double Dist, int32 Bridge, int32 Tunnel, double PivotZ);
	friend class AWbChainDraw;     // 2a: the node event's sparks
	void Puff(const FVector& At, int32 Count, uint8 Type, float Scale = 1.0f);
	void DrawMeshes();
	void DrawParticles(float Dt);
	UInstancedStaticMeshComponent* Comp(FName Mesh);
	void Caches(bool bAll, const TArray<FIntPoint>* Tiles);

	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> Comps;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> PuffComps;   // dust, leaves, crumbs
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> PuffMids;

	// what is drawn now, per tile
	int32 W = 0, H = 0;
	TArray<uint8> Bits;                 // drawn bits per tile
	TArray<uint8> TreeCount;
	TArray<int8> Points;                // (W+1) x (H+1)
	TMap<int32, TArray<FWbPart>> Parts; // tiles with anything drawn
	TMap<uint32, TArray<FWbPart>> BridgeParts, TunnelParts;

	TArray<FItem> Items;
	TArray<FParticle> Particles;
	TMap<int32, FEase> Eases;           // grid point index -> easing
	TArray<FIntPoint> EaseTiles;
	FRandomStream Rng{ 1908 };
	FVector2D NextOrigin = FVector2D::ZeroVector;
	bool bHaveOrigin = false;
	bool bWorldChange = false;   // sound-3 (2b): the change being added came without a command's origin (the world's own)
	float NextSpeed = 1.0f;
	bool bNextReverse = false;
	int32 Started = 0;
	// tune (read once)
	float DustSize = 1.3f, DustAlpha = 0.95f, DustZoom = 1.0f;   // the dust puff (anim.dust_size, anim.dust_alpha); its zoom factor per frame
	float DropCm = 140, Overshoot = 1.25f, SettleS = 0.12f, HeavyS = 0.17f, RemoveS = 0.15f, StepS = 0.025f, RippleS = 0.23f, EaseS = 0.12f;
};
