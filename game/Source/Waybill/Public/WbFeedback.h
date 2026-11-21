// F8, Shift+F8: a note from a playtest (kept from the old game, adapted).
//
// F8 takes the picture as seen (with the interface) and one without it, pauses the game and opens a note over the
// frozen frame: drag to mark a part of the screen (a numbered box), right-click a box to remove it, type a note for
// each box and one for the whole; Enter saves, Escape throws it away. Shift+F8 saves the same at once, without a note.
// One folder per note under Saved/Feedback/<yyyy-mm-dd_hh-mm-ss>/: shot.png, shot_clean.png, shot_marked.png, notes.md,
// debug.json (build, seed, tick, camera, frame times, graphics, tool, and under each box the tile, its corner heights,
// its pieces and the trains on it) and game.wbsave (the core's saved state; start with -load=<file>).
// tools/feedback/pull.sh fetches them.
#pragma once

#include "CoreMinimal.h"
#include "Ui/WbUiCore.h"

class UWbGame;

class WAYBILL_API FWbFeedback
{
public:
	explicit FWbFeedback(UWbGame* InGame) : Game(InGame) {}
	bool IsOpen() const { return Stage != 0; }
	/** Keys first come here; true when the note took it. */
	bool Key(const FKey& K, bool bShift, bool bCtrl, bool bAlt, uint32 CharCode);
	bool Char(TCHAR Ch);
	/** Kind 0 move, 1 down, 2 up (device pixels). */
	bool Mouse(int32 Kind, int32 Button, const FVector2f& DevicePx);
	void Tick();
	bool OnShot(int32 Width, int32 Height, const TArray<FColor>& Pixels);
	void Paint(FWbDraw& D, float Scale, float W, float H);
	/** The clean shot is being taken: the interface draws nothing. */
	bool WantsClean() const { return Stage == 2 || Stage == 5; }

private:
	struct FMark { FVector2f A = FVector2f::ZeroVector, B = FVector2f::ZeroVector; FString Note; };
	void Start(bool bInQuick);
	void Finish(bool bSave);
	FString Context();
	FString Point(const FVector2f& DevicePx) const;
	static FWbRect RectOf(const FMark& B);

	UWbGame* Game = nullptr;
	int32 Stage = 0;          // 0 idle, 1 shot with the interface asked, 5 interface hidden for a frame, 2 clean shot asked, 3 note open, 4 marked shot asked
	int32 Wait = 0, Waited = 0;
	bool bQuick = false;
	FString Dir, Name, Json, ShotLine;
	TArray<FMark> Boxes;
	FString General;
	int32 Focus = -1;
	bool bDrag = false;
	FVector2f DragA = FVector2f::ZeroVector, DragB = FVector2f::ZeroVector, Pointer = FVector2f::ZeroVector;
	int32 PrevSpeed = 1;
	int32 ShotW = 0, ShotH = 0;
	TArray<FWbRect> Fields;
	FWbRect SaveR, CancelR, PanelR;
	float LastScale = 1.0f;
};
