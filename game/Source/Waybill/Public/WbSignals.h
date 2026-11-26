// Step 1c in the game (the notes of step 1c-signals section 4): the signals as drawn (posts, arms that swing between
// danger and clear with a small bounce, a lamp that reads from far), the ghost of what the signal tool or the helper
// would place (with the helper's reasons), the reserved paths as a soft band on the ballast, the wrecks of a crash
// with their smoke, and the cards at the bottom left (a crash's news line, hints when trains block each other).
//
// Meshes by the art's contract (the notes of step 1c-assets): sg_<kind>_post (pivot on the track's centre line at the
// formation, +X the trains' direction, the post on their right), sg_block_arm / sg_path_arm (pivot on the spindle at
// (-26, 260, 560) cm in the post's frame; clear = Roll -45), sg_lamp_red / sg_lamp_green (in place, the post's frame).
// Until they are imported, plain stand-ins of the same sizes are built here.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbMotion.h"
#include "UObject/StrongObjectPtr.h"
#include "WbCore.h"
#include "WbSignals.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UWbGame;

UCLASS()
class WAYBILL_API AWbSignals : public AActor
{
	GENERATED_BODY()

public:
	/** Step 4a: every signal is drawn as a colour light now (the third age, once the art's lights are imported). */
	bool LightsNow() const;
	AWbSignals();
	void Init(UWbGame* InGame);
	/** Every frame after the core's ticks: signals, arms, lamps, reserved paths, wrecks, smoke, cards. */
	void TickSignals(float Dt);
	/** A new map or a load: everything drawn again, no animation. */
	void Reset();

	/** The ghost: signals a command or the helper would place (bOk false: drawn red). */
	void ShowGhost(const TArray<wbg::SignalView>& Add, const TArray<wbg::SignalView>& Remove, bool bOk);
	void ClearGhost();
	/** The helper's reasons, at their ghost signals (the interface draws them as small tags). */
	struct FReason { FVector World; FString Text; };
	TArray<FReason> Reasons;
	/** The suggestion's tiles, outlined while pointing (Suggest). */
	TArray<FIntPoint> SuggestArea;

	/** A card's or the tool's control (card_show_*, card_fix_*, card_close_*, sig_kind_*, sig_suggest, sig_every). */
	bool Action(const FString& Id);

	/** The post's transform (Unreal) of a signal as the core places it. */
	static FTransform ViewXf(const wbg::SignalView& V);
	/** The views of the given signals in a state (the preview's, for the ghost). */
	static TArray<wbg::SignalView> ViewsOf(const wbg::Core& C, const std::vector<wbg::SignalAt>& Which);
	/** Where a piece's signal stands for a direction (by the chord's middle; ghosts without a view). */
	static bool PostXf(const wbg::Core& C, int32 X, int32 Y, uint8 Piece, uint8 Dir, FTransform& Out);
	/** The tool's choice: the piece of a tile nearest a point in it (fractions 0..1) and the direction whose trains have
	 *  that point on their right (where the post stands). */
	static bool PieceAndDir(const wbg::Core& C, int32 X, int32 Y, double Fx, double Fy, uint8& OutPiece, uint8& OutDir);

	static const TCHAR* KindName(wbg::SignalKind K);
	/** Scripts only (fakesig): signals drawn without the core, to judge the models, the arms and the lamps. */
	void AddFake(int32 X, int32 Y, uint8 Piece, uint8 Kind, bool bBackward, bool bGreen);
	void SetFakeAspect(bool bGreen) { for (wbg::SignalView& V : Fake) { V.green = bGreen; } bFakeDirty = true; }
	void ClearFake() { Fake.Reset(); bFakeDirty = true; }
	/** The status line of a train that waits at a signal (English), else empty. */
	FString WaitText(uint32 Train) const;
	/** Crashes seen so far (scripts). */
	int32 CrashesSeen() const { return SeenWrecks.Num(); }
	int32 NumDrawn() const { return DrawnSignals; }

private:
	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	UInstancedStaticMeshComponent* Comp(FName Mesh, TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Set, UMaterialInterface* Override, bool bShadow, int32 CustomFloats = 0);
	UStaticMesh* MeshFor(FName Name);
	void SetAll(UInstancedStaticMeshComponent* C, const TArray<FTransform>& Xf);
	TMap<const UInstancedStaticMeshComponent*, FWbMotion> MotionOf;     // fix-2a: each component's last frame (motion vectors)
	UMaterialInterface* LampMaterial(bool bGreen);

	UPROPERTY(Transient) TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> Main;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> Ghosts;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> Wrecks;
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> BandMesh;     // fix-2a: the reserved paths, one ribbon
	uint32 BandHash = 0;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BandTint;     // fix-2a: M_WbBand, when built
	bool bBandTried = false;
	FLinearColor BandCol = FLinearColor::Black;
	float BandOp = -1.0f;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Smoke;     // crash smoke (the steam puff, dark)
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Dust;      // the puff when a signal is placed
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DustMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GhostOk;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GhostRed;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BandMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LampRed;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LampGreen;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SmokeMid;
	TMap<FName, TStrongObjectPtr<UStaticMesh>> MyMeshes;

	// one drawn signal head (a two-way signal has two)
	struct FHead
	{
		FTransform Post;
		uint8 Kind = 0;
		bool bGreen = false;
		float Arm = 0.0f, ArmV = 0.0f;   // 0 danger .. 1 clear, and its speed (a spring: overshoot and settle)
		float Born = -1.0f;              // seconds since placed (the build animation), < 0 none
	};
	TMap<uint64, FHead> Heads;
	// step 4a: the turn's flick (each head's moment, and whether its click was heard)
	FVector LightLampC() const;
	uint64 FlickSerial = 0;
	TMap<uint64, float> FlickAt;
	TSet<uint64> FlickHeard;
	TArray<wbg::SignalView> Fake;
	bool bFakeDirty = false;
	uint64 SeenRevision = ~0ull, SeenTick = ~0ull;
	bool bFirst = true;
	int32 DrawnSignals = 0;
	void Refresh(bool bAnimateNew);
	void DrawHeads(float Dt);
	void DrawBand();
	void DrawWrecks(float Dt);
	void UpdateCards();

	// the crash: smoke puffs and wrecks seen
	struct FPuff { FVector P, V; float Age = 0, Life = 4, Size = 300; };
	TArray<FPuff> Puffs, DustPuffs;
	void DrawDust(float Dt);
	// 1c round 2: the one hint when two trains share track without any signal (once per game)
	bool bNoSignalHintDone = false;
	bool bNoSignalHintShown = false;
	TMap<uint32, float> SmokeDebt;
	TSet<uint32> SeenWrecks;
	struct FNews { uint32 Wreck = 0; FString Text; FVector At; double Born = 0; FString Key; bool bArrival = false; };
	TSet<uint32> Arrived;     // stations a train has stood at (the first arrival is news, once per station)
	TArray<FNews> News;
	TSet<FString> Dismissed;
	TMap<FString, double> CardBorn;
	TSet<uint32> HintsSeen;
	TMap<uint32, bool> Waiting;     // trains waiting at a signal last tick (their start gives a whistle)
	double Clock = 0.0;
	uint64 CardsTick = ~0ull, CardsRevision = ~0ull;
	bool bCardsDirty = true;
	FRandomStream Rng{ 1902 };
};
