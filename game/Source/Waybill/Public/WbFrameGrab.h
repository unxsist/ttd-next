// s3b-sharp: a measuring tool. Grabs a crop of every rendered game frame as the player sees it (after TSR and the
// post-processing, before the interface) in real time: the crop is copied on the GPU and read back a few frames later,
// so no frame waits for it (a screenshot reads the whole frame back and stalls; the films freeze the world for a frame
// or more before every still, so a train in a film has always stood still for a frame: what the earlier proofs of the
// moving trains showed). Script: `grab NAME FRAMES W H` starts, `grabend` waits until the PNGs and grab.csv are written
// to <out>/grab/NAME/. The crop follows `train.grab_vehicle` (a vehicle of the train `train.trace` names) or stays put.
#pragma once

#include "CoreMinimal.h"
#include "SceneViewExtension.h"

class FRHIGPUTextureReadback;

class WAYBILL_API FWbFrameGrab : public FSceneViewExtensionBase
{
public:
	FWbFrameGrab(const FAutoRegister& AutoRegister);
	virtual ~FWbFrameGrab();
	static FWbFrameGrab& Get();
	/** The grabber when one was ever started (none in play). */
	static FWbFrameGrab* IfAny();

	/** Game thread: grabs the next Frames rendered game frames, a W x H crop each. */
	void Start(const FString& InName, int32 Frames, FIntPoint InSize);
	/** Game thread, each frame before the view is drawn: the crop's middle (viewport pixels) and a line for grab.csv. */
	void SetCentre(const FVector2f& Px, const FString& InNote);
	/** Game thread: capturing, reading back or writing. */
	bool IsBusy() const;
	/** Game thread, every frame: hands the finished frames to a writer. */
	void TickGame();

	virtual void SetupViewFamily(FSceneViewFamily& InViewFamily) override {}
	virtual void SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView) override {}
	virtual void BeginRenderViewFamily(FSceneViewFamily& InViewFamily) override;
	virtual void PostRenderViewFamily_RenderThread(FRDGBuilder& GraphBuilder, FSceneViewFamily& InViewFamily) override;

protected:
	virtual bool IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const override;

private:
	struct FReq { uint32 FrameNumber = 0; int32 Index = 0; FIntPoint Origin = FIntPoint::ZeroValue; double T = 0.0; FString Note; };
	struct FShot { FReq Req; TArray<FColor> Px; };
	struct FSlot { TUniquePtr<FRHIGPUTextureReadback> Rb; bool bBusy = false; FReq Req; uint64 Order = 0; EPixelFormat Fmt = PF_Unknown; };

	mutable FCriticalSection Lock;
	// game thread (Pending and the counts are shared under Lock)
	FString Name;
	FIntPoint Size = FIntPoint::ZeroValue;
	int32 Want = 0, Asked = 0;
	FVector2f Centre = FVector2f(-1.0f, -1.0f);
	FString Note;
	bool bSaving = false;
	TAtomic<bool> bWriting{ false };
	TMap<uint32, FReq> Pending;     // by the view family's frame number, game thread -> render thread
	// render thread (Shots, Dropped and Format handed over under Lock)
	TArray<FSlot> Slots;
	FIntPoint SlotSize = FIntPoint::ZeroValue;
	uint64 NextOrder = 0;
	int32 Dropped = 0, Done = 0;
	FString Format;
	TArray<FShot> Shots;
	void Drain_RenderThread(bool bAll);
};
