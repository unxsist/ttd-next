// Ambient life, the drawing half: animated figures as instanced static meshes.
//
// A figure, animal or bird is a static mesh whose material (M_Life, Tools/Editor/wb_life.py) moves the
// vertices from two textures: one column per vertex, one row per frame, clips stacked (the contract is
// docs/art/asset-contract.md, "Animated life"). One instanced component per mesh draws every copy; each
// instance carries which rows it plays and how far it has blended from one clip to the next.
#pragma once

#include "CoreMinimal.h"

class AActor;
class UInstancedStaticMeshComponent;

/** The clips the game knows how to use. A kind that lacks one falls back along FWbLifeKind::Resolve(). */
enum class EWbClip : uint8
{
	Idle, Walk, Talk, Sit, Wave, StepUp, Push, Work,
	Graze, Trot, Lie,
	Swim, Dabble, Waddle,
	Fly, Glide, Perch,
	Run, Drive, Peck,
	Count, None = 255
};

struct FWbLifeClip
{
	FName Name;
	int32 Row = 0;          // first row in the textures
	int32 Frames = 1;       // a looping clip has one more row, a copy of its first
	bool bLoop = true;
	float StrideM = 0.0f;   // ground covered by one loop of a locomotion clip
	float Seconds(float Fps) const { return Frames / FMath::Max(Fps, 1.0f); }
};

/** One animated (or plain) mesh and every instance of it. */
struct FWbLifeKind
{
	FName Asset;
	bool bVat = false;
	float Fps = 30.0f;
	FBox BoundsM = FBox(ForceInit);          // the rest pose, Blender metres
	TArray<FWbLifeClip> Clips;
	int8 ClipOf[int32(EWbClip::Count)];      // index into Clips, or -1

	/** The clip to play for a wish, falling back to the nearest thing the kind has (-1: it has nothing). */
	int32 Resolve(EWbClip Wish) const;
	bool Has(EWbClip Clip) const { return Clip < EWbClip::Count && ClipOf[int32(Clip)] >= 0; }
	const FWbLifeClip* Get(EWbClip Clip) const { const int32 I = Resolve(Clip); return I >= 0 ? &Clips[I] : nullptr; }
	/** Metres a second at which the walk (or another locomotion clip) plays at the speed it was animated. */
	float NaturalSpeed(EWbClip Clip) const;

	// ---- drawn ----
	TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
	TArray<FTransform> Transforms, Previous;
	TArray<float> Custom;                    // Floats per instance
	int32 Floats = 0;
	int32 Count = 0;
	int32 Built = 0;                         // instances the component has
	TArray<int32> Free;                      // slots given back (Release), handed out again by Add
	bool bFresh = true;                      // nothing has a previous place yet
};

/** What an instance plays: a clip, the clip it is leaving, and how far the change has come. */
struct FWbLifeAnim
{
	int8 Clip = -1;         // index into the kind's clips
	int8 From = -1;         // blending away from this one; -1 when settled
	float Blend = 1.0f;     // 0 = all From, 1 = all Clip
	double Frame = 0.0;     // frames played of Clip, not wrapped
	double FromFrame = 0.0;

	/** Starts a clip (a no-op when it already plays). StartFrame < 0 keeps the phase of the clip being left. */
	void Play(int32 NewClip, double StartFrame);
	/** Moves on by Frames of the clip and DeltaSeconds of blending. */
	void Advance(double Frames, double FromFrames, double DeltaSeconds, double BlendSeconds = 0.35);
};

class WAYBILL_API FWbLifeRender
{
public:
	/** Custom data layout of M_Life. */
	static constexpr int32 VatFloats = 7;

	void Init(AActor* InOwner) { Owner = InOwner; }
	/** The kind that draws an asset; -1 when the asset has no mesh. Reads the sidecar's "vat" block. */
	int32 KindOf(FName Asset);
	FWbLifeKind& Kind(int32 Index) { return Kinds[Index]; }
	const FWbLifeKind& Kind(int32 Index) const { return Kinds[Index]; }
	int32 NumKinds() const { return Kinds.Num(); }

	/** A new instance; returns its slot. Seed picks its shade; Weather (the asset masters' floats 7..10) for plain meshes. */
	int32 Add(int32 KindIndex, uint32 Seed, const struct FWbWeatherInstance* Weather = nullptr);
	/** This frame's place and pose of an animated instance. */
	void Set(int32 KindIndex, int32 Slot, const FTransform& Transform, const FWbLifeAnim& Anim);
	/** This frame's place of an animated instance too small on screen to see move: the rest pose, at no cost in the shader. */
	void SetFar(int32 KindIndex, int32 Slot, const FTransform& Transform);
	/** This frame's place of a plain instance (a cart, a wheel, a trolley). */
	void SetTransform(int32 KindIndex, int32 Slot, const FTransform& Transform);
	/** Out of sight (indoors, aboard): drawn nowhere. */
	void Hide(int32 KindIndex, int32 Slot);
	/** Hidden for good and its slot given back, so a person who changes figure (a recast, the clothes of a new era) leaves nothing behind. */
	void Release(int32 KindIndex, int32 Slot);

	/** Once a frame, after every Set: hands the frame to the renderer. bCut: nothing keeps its previous place. */
	void Push(bool bCut);

	struct FStats { int32 Kinds = 0, Instances = 0, Far = 0; double PushMs = 0.0; };
	/** Whether the figures cast shadows (life.shadows). */
	void SetShadows(bool bCast);
	const FStats& GetStats() const { return Stats; }

	/** The row of the textures a frame of a clip lies on. */
	static float RowOf(const FWbLifeClip& Clip, double Frame);

private:
	void Ensure(FWbLifeKind& K);

	AActor* Owner = nullptr;
	TArray<FWbLifeKind> Kinds;
	TMap<FName, int32> KindIndex;
	FStats Stats;
	bool bShadows = true;
};
