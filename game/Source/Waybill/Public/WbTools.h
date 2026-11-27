// The build tools (docs/steps/1a section 5): raise, lower, the track drag, remove, bridge, tunnel, train. While the
// pointer points or drags, each tool asks the core for a preview of the command it would send; on release (or a
// click) it sends exactly that command. The ghost, the tag at the pointer and the hint line show the preview.
#pragma once

#include "CoreMinimal.h"
#include "WbCore.h"

class UWbGame;

enum class EWbTool : uint8 { None, Track, Bridge, Tunnel, Raise, Lower, Train, Station, Depot, Pick, Signal, Works /* 2a */ };

class WAYBILL_API FWbTools
{
public:
	explicit FWbTools(UWbGame* InGame) : Game(InGame) {}

	EWbTool GetTool() const { return Tool; }
	void SetTool(EWbTool T);
	bool IsRemove() const { return bRemove; }
	void SetRemove(bool bOn);
	/** The group the tool belongs to (0 rail, 1 land, 2 train). */
	static int32 GroupOf(EWbTool T) { return T == EWbTool::Signal ? 0 : T == EWbTool::Raise || T == EWbTool::Lower ? 1 : T == EWbTool::Train ? 2 : T == EWbTool::Pick ? 3 : 0; }
	/** The station's direction (0 W-E, 1 S-N) and the depot's exit (0 W, 1 E, 2 S, 3 N); Turn (Z) steps the one in use. */
	int32 StationAxis = 0;
	int32 DepotExit = 1;
	bool bDepotExitSet = false;     // turned by hand: no longer follows the nearest track
	void Turn();
	/** 2a: the Works tool's quarter turns (Z) and the footprint it would take round the tile under the pointer. */
	int32 WorksTurn = 0;
	mutable FIntPoint QuietTile = FIntPoint(-1, -1);     // just placed a works here: no ghost until the pointer moves
	mutable int32 QuietReach = 0;   // 2b (finding 8): tiles round QuietTile that stay quiet (a tall works moves the tile under the pointer)
	bool InQuiet() const { return QuietTile.X >= 0 && FMath::Abs(HoverTile.X - QuietTile.X) <= QuietReach && FMath::Abs(HoverTile.Y - QuietTile.Y) <= QuietReach; }
	FIntRect WorksTiles() const;
	/** n5-first: the Works tool points at the guide's ghost (its click builds the ghost where it stands). */
	bool OnGuideGhost() const;
	/** Step 3 round 2 (the newcomer's finding 1): the tool in hand is the guide's ghost's own (the Station tool for a
	 *  station ghost, Track for the line, Depot for the depot) ... */
	bool IsCmdGhostTool() const;
	/** ... and the pointer is on the ghost (a tile round it counts): the preview is the ghost, one click builds it. */
	bool OnCmdGhost() const;
	/** ... the pointer is on the guide's dotted way (a tile round it counts), with no tool or the Track tool: one click
	 *  builds it (the newcomer's finding 2). */
	bool OnHintLine() const;
	/** step 3 round 2 (the newcomer's finding 2): the platforms' open ends: the tile beyond each platform's end along its
	 *  axis with no track there along that axis (Dir: the way out, as a tile step). Kept per map revision. */
	struct FOpenEnd { FIntPoint Tile; FIntPoint Dir; };
	const TArray<FOpenEnd>& OpenEnds() const;
	/** Add stop: the station or depot under the pointer (0 none) while picking orders. */
	uint32 PickStation = 0, PickDepot = 0;
	/** 1c: the signal tool's kind (path first and default), the Suggest mode, the drag's spacing in tiles. */
	wbg::SignalKind SignalKind = wbg::SignalKind::Path;
	bool bSuggest = false;
	int32 SignalEvery = 4;
	/** Step 3: the bridge tool's kind (0 a girder bridge, 1 a brick viaduct), chosen in its fold-out before the drag. */
	uint8 BridgeKind = 0;
	/** The tile a drag began on (-1, -1 when none). */
	FIntPoint DragStartTile() const { return DragStart; }
	/** The strip's controls of the signal tool (sig_kind_N, sig_suggest, sig_every). True when it was one. */
	bool SignalAction(const FString& Id);
	/** The helper's suggestion under the pointer (Suggest mode). */
	wbg::Suggestion Suggestion;
	/** signals-2 (2b): a tray icon leads to the helper's answer for a place: the signal tool in Suggest mode with that
	 *  place's suggestion held on screen (the camera goes to it) until the pointer comes over other track, a click on the
	 *  map places it, or the tool is dropped. False when the helper has nothing to place there. */
	bool SuggestAt(FIntPoint Tile);
	FIntPoint PinnedSuggest = FIntPoint(-1, -1);
	static const TCHAR* Name(EWbTool T);
	static EWbTool FromName(const FString& S);

	/** Left button on the world. */
	void Press(bool bCtrl);
	void Release();
	/** Escape or a right click: drop the drag (or the tool). */
	void Cancel();
	bool IsDragging() const { return bDragging; }
	/** Every frame: where the pointer is on the map, and the preview when the command it means has changed. */
	void Tick();
	/** Forces the preview to be asked again (after undo, a new map). */
	void Invalidate() { bHaveLast = false; }

	// ---- what the interface shows ----
	bool bHover = false;            // the pointer is on the map
	FVector HitUE = FVector::ZeroVector;
	FIntPoint HoverTile = FIntPoint(-1, -1);
	FIntPoint HoverPoint = FIntPoint(-1, -1);
	bool bHasPreview = false;       // a command is shown
	bool bPreviewOk = false;
	wbg::Result Preview;
	FString Tag;                    // at the pointer: length and price
	FString Hint;                   // the hint line: what to do, or why not (translated when drawn)
	bool bHintIsReason = false;     // the hint is a refusal (drawn in the warning colour)
	/** The last command sent and its outcome (scripts check it). */
	wbg::Result LastExec;
	bool bLastExecOk = false;
	int32 ExecCount = 0;
	/** FPlatformTime::Seconds() of the last refused command (-1e9 none): an undo right after it undoes nothing. */
	double RefusedAt = -1e9;

	/** 2a: what a command costs in goods ("60 timber"; "+60 timber" given back; empty when free). There is no money. */
	static FString CostText(const wbg::Result& R);
	/** The same as pictures: ("good_timber", 480) per good, the count without its sign (playtest 2b finding 8). */
	static TArray<TPair<FName, int64>> CostGoods(const wbg::Result& R, bool& bRefund);

public:
	/** playtest 2a: also used by a plain click on the world (UWbGame::ClickWorld), so it reads the tile under the click, not last frame's. */
	void UpdateHover();
	/** s3c-track: the ends of the pieces a command adds that meet nothing (track, a platform along, a depot, a bridge or tunnel end). */
	int32 LooseEnds(const wbg::Result& R) const;
private:
	bool CommandNow(wbg::Cmd& Out, TArray<wbg::PieceRef>& ExtraRed) const;
	void Show(const wbg::Cmd& Cmd, const TArray<wbg::PieceRef>& ExtraRed);
	void ClearShown();
	void UpdateHint();
	uint8 NearestPiece(int32 X, int32 Y, double Fx, double Fy, bool bExisting) const;
	bool SignalCommand(wbg::Cmd& C) const;
	/** 2b: the one Remove: the command that takes away whatever lies under the press (false: track, by the drag). */
	bool RemoveCommand(wbg::Cmd& C) const;
	void ShowSignal(const wbg::Cmd& C);
	uint8 DragPiece = 0xFF, DragDir = 0;     // the signal drag's first piece and direction
	mutable FIntPoint SuggestTile = FIntPoint(-1, -1);     // signals-2: Suggest just placed here: no "already in place" until the pointer moves
	static bool SameCmd(const wbg::Cmd& A, const wbg::Cmd& B);

	UWbGame* Game = nullptr;
	EWbTool Tool = EWbTool::None;
	bool bRemove = false;
	bool bCtrlDrag = false;
	bool bDragging = false;
	int32 GhostPress = 0;     // step 3 round 2: the press was on the guide's ghost (1) or its dotted way (2): a click there builds it
	FIntPoint DragStart = FIntPoint(-1, -1);
	int32 DragFx = 128, DragFy = 128;
	TArray<FIntPoint> DragPoints;     // raise and lower: the points passed
	FVector2D HoverFrac = FVector2D(0.5, 0.5);
	bool bHaveLast = false;
	wbg::Cmd Last;
	uint64 LastRevision = 0;
	bool bLastValid = false;
	mutable TArray<FOpenEnd> OpenEndsV;
	mutable uint64 OpenEndsRev = ~0ull;
	/** s3c-track (the M16 video: a drag beside the first station laid a loose three-piece stub ten times): a drag that
	 *  starts or ends on or beside track takes, among a few commands of the same intent, the one that leaves the fewest
	 *  added piece ends meeting nothing (FWbTools::JoinTrack). Kept per drag key and map revision. */
	bool JoinTrack(wbg::Cmd& C, const FIntPoint& S, const FIntPoint& E) const;
	mutable uint64 JoinKey = ~0ull, JoinRev = ~0ull;
	mutable wbg::Cmd JoinCmd;
	mutable bool bJoinChanged = false;
	mutable TMap<FIntPoint, int32> PlatformAxis;     // platform tile -> its axis (0 along x, 1 along y), per revision
	mutable uint64 PlatformRev = ~0ull;
};
