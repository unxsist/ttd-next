// Life at the works (night of 2026-11-23, helper life-works): for show only. Nothing here is game state and nothing is
// written back. It reads the chain's views (FWbChain: the sites, which train loads where) and the land's height, and
// makes the places of work visibly work, so the picture tells what the game says is happening:
//
//   the woodcutters' camp   an axeman and two sawyers at a felled trunk, a horse dragging a log from the wood's edge to
//                           the pile with its man, a man on the loading bank. Busy while the camp cuts; when its pile is
//                           full the sawyers go into the hut and the rest stand.
//   the sawmill             the saw's sash and flywheel going while it works (art-age's parts), a man poling logs at the
//                           pond, one at the log deck, one carrying planks to the yard, one stacking. Still without logs.
//   the crane               at every works' loading bank: its jib swings a load from the pile out over the bank's edge
//                           while a train loads at a station that serves the works, and back in while one unloads, a
//                           swing for every change of the counts; a man on the bank works with it. It stands at rest
//                           when no train is there.
//   later tonight           the pit's winding wheel, the mine's tub, the ironworks' skip and men, a town's building sites.
//
// How: the figures are single static meshes (art/blender/tiles/life_works.py, lf_wk_*), instanced per model. Men who work
// on the spot are posed by the material M_TileWork from per-instance custom data (0 the stroke's phase, 1 how much they
// work, 3 fade); men and the horse who walk use the walking material of the people (M_TileLife). Cranes, wheels and saws
// are rigid parts turned by the game, with motion vectors (WbMotion.h). No bones, no animation on the CPU.
// Nothing pops: every figure is there from the start, fades with the zoom as the people do, and cross-fades in place
// when a man picks something up, puts it down or stops work. Tune keys life.works* (each part behind a switch).
//
// Ownership (the notes of step 2b): this actor draws wk_crane_jib, _chain, _hook, the wk_crane_load_*,
// wk_sawmill_saw, wk_sawmill_wheel, wk_pit_wheel, wk_mine_tub and wk_ironworks_skip at every works, always (at rest
// when nothing happens); the works' own drawing (AWbChainDraw) draws everything that stands still.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbWorksLife.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class AWbCameraRig;
class UWbGame;
struct FWbWorksLifeState;

UCLASS()
class WAYBILL_API AWbWorksLife : public AActor
{
	GENERATED_BODY()

public:
	AWbWorksLife();
	virtual void BeginDestroy() override;
	/** The world's one AWbWorksLife (spawned on first use). */
	static AWbWorksLife* Get(UWorld* World);
	virtual void Tick(float Dt) override;

	/** For the scripted player and the log: places with a crew, figures out, figures at work now, cranes swinging. */
	FIntVector4 Counts() const;

private:
	void Rebuild();
	void Activity();
	void Step(float Dt);
	void Draw();
	UInstancedStaticMeshComponent* Comp(int32 Mesh);

	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	UPROPERTY(Transient) TObjectPtr<AWbCameraRig> Rig;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Ism;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> OwnMeshes;     // life.works_standins: plain shapes for filming
	FWbWorksLifeState* St = nullptr;
};
