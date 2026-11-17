// Building: the tools the player lays a railway with, and what is under the cursor.
//
// One actor (spawned by the railway). It turns the pointer into commands through the core's own
// tools (wb::tool, docs/core/api.md section 14), shows the plan of the command as a ghost in the
// world, and submits it on release. It owns no game state and decides nothing about the route:
// the ghost is the core's plan, drawn; what is built is exactly what was shown.
//
// For the interface (the build bar, the hotkeys, the price label):
//
//     AWbBuild* Build = AWbBuild::Get(this);
//     Build->SetTool(EWbBuildTool::Track);            // or Remove, Platform, Depot, None
//     const FWbBuildState& S = Build->GetState();      // every frame: cost and its split, problems, hint
//     Build->Cancel();                                 // Esc, right click
//     Build->SetPointerBlocked(true);                  // while the cursor is over a window of yours
//     Build->bDrawLabels = false;                      // once you draw the price and the problems yourself
//     FWbPick Pick; Build->PickAtPointer(Pick);        // track, platform, depot or train under the cursor
//
// With the interface on, the build bar is the master: this actor follows UWbUiSubsystem's tool in hand
// (OnToolChanged: "track", "station", "depot", "remove"), takes its pointer from the interface's input
// (GetWorldPointer: a real mouse or a script's, and never a press that began on a pane) and hands the
// strip its readout (SetToolReadout). Without the interface (-wbnoui) the tools have keys of their own:
// T track, Y remove, N platform, M depot, Esc or a right click to put the drag and then the tool away.
// The track tool's options come from the bar's strip (Q W E R: straight first, slant first, and the same two
// keeping the line level); without the interface B bends the other way (a platform: turns it a quarter),
// L keeps the line level, and [ and ] shorten and lengthen a platform that is clicked, not dragged.
//
// The tools:
//   Track     press on a node (the middle of a tile's edge), drag to another, release. The route is
//             the core's: a run, at most one 45 degree bend, a run; banks, cuttings, bridges and
//             tunnels as the land asks. Where the pointer's node cannot be reached the route ends
//             at the nearest node that can, and the ghost shows that.
//   Remove    the same drag; the plan shows what goes and what comes back.
//   Platform  press on a tile, drag along the track's axis for the length, release.
//   Depot     point at a tile; the depot's track leaves by the edge nearest the pointer. Click.
//   Signal    click a piece of track: a path signal at the end of the piece nearer the pointer, facing trains
//             that run towards it (click it again to take it away); or drag along track for one every few
//             tiles facing the way of the drag. With "both ways", two-way pairs. The label says how long a
//             train may be to wait there.
//
//   Upgrade   the same drag along track: the stretch is wired for electric trains, relaid for high speed (wired too), or
//             taken back to plain track; old track keeps working meanwhile. The price is the difference.
//
//   Land      click a corner of the land to raise it (or lower it) a metre, or the four corners of a tile;
//             hold the button and draw over the land to do the same to every corner the pointer passes. The
//             neighbours follow as far as the slopes need; track keeps its level, its banks and cuttings grow.
//
// The reserved path of the selected train (its window in front, or the train under the pointer while no tool
// is in hand) is drawn as a thin ribbon from its head to where its authority ends.
//
// The ghost is engine styling: boxes in one unlit material, drawn over the world. Blue-white is
// what will be built, amber a bank, umber a cutting, steel a bridge, violet a tunnel, red a
// piece with a problem; a problem's sentence stands at its tile.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/HUD.h"
#include "WbBuild.generated.h"

class AWbRailWorld;
class FWbRailSim;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;

UENUM()
enum class EWbBuildTool : uint8 { None, Track, Remove, Platform, Depot, Signal, Land, Upgrade, Road, RoadStop, RoadDepot, Canal, Lock, Quay, Shipyard, Airport };   // Engine A: road, water and air tools (night 3)

/** One problem of the plan in hand, in words, where it is. */
struct FWbBuildProblem
{
	FString Text;
	FVector MapPos = FVector::ZeroVector;   // map metres, on the ground of its tile (or at the pointer when it has no place)
	int32 TileX = -1, TileY = -1;
};

/**
 * build-lead (quality pass): what a linear plan is made of, from start to end (docs/ui/building.md 3.2): the line on the
 * ground, on a bank, in a cutting, over a bridge, through a tunnel. The interface shows them as chips in the strip and
 * as tags at MapPos; the ghost draws each as what it will be.
 */
enum class EWbPartKind : uint8 { Ground, Embankment, Cutting, Bridge, Tunnel, Crossing, Site, Relaid, Cleared, Road, Canal, Lock };   // the core's wb::PartKind, then Road

struct FWbBuildPart
{
	EWbPartKind Kind = EWbPartKind::Ground;
	FString Label;               // in words, for the tag: "Masonry arches · 230 m · 14 m tall", "Tunnel · 184 m", "Cutting · 5 m deep"
	FString Why;                 // why the tool chose it, when it is a structure ("the land is 5 m below; a bank stands 3 m at most"), or empty
	int32 Tiles = 0;
	double LengthM = 0.0;
	double ExtentM = 0.0;        // tallest bank, deepest cutting, tallest pier, deepest cover
	int64 Cost = 0;
	int32 TopSpeedKmh = 0;       // a bridge kind that holds trains to a speed (0: none)
	bool bBad = false;           // refused somewhere in it: its tag is red
	bool bTag = false;           // worth a tag in the world (structures; banks and cuttings over 4 m); chips show all but Ground
	double FromM = 0.0, ToM = 0.0;   // along the route from its start
	FVector MapPos = FVector::ZeroVector;   // the tag's anchor: the part's middle, on top of what will stand there (map metres)
};

/** build-lead: one node of the line's side profile (the interface draws the land, water and the line over it). */
struct FWbProfilePoint
{
	float DistM = 0.0f;          // along the route from its start
	float GroundM = 0.0f;
	float WaterM = -1.0e9f;      // the water surface here, or below -1e8 when dry
	float TrackM = 0.0f;         // the rail base
	uint8 Layer = 0;             // of the piece leading here: 0 ground (bank, cutting), 1 bridge, 2 tunnel
	bool bBad = false;
};

/** build-lead: a fix the tool found for a refused plan (docs/ui/building.md 3.5): the key that takes it, and what it does. */
struct FWbBuildFix
{
	FString Key;                 // "F" (ApplyFix(0)); the interface shows it in the problem's tag and the strip
	FString Text;                // "Stop before the house: 31 tiles, £3,100", "Slant first builds it: £12,400"
	int64 Cost = 0;
};

/** build-lead: how the track tool solves height (docs/ui/building.md 3.3). */
enum class EWbHeightMode : uint8 { Follow, Level, NoStructures };

/** What the interface shows about the tool in hand. Read it every frame. */
struct FWbBuildState
{
	EWbBuildTool Tool = EWbBuildTool::None;
	bool bDragging = false;      // the button is down on a drag
	bool bHasPlan = false;       // a plan is shown (Cost and the rest are its)
	bool bOk = false;            // the plan has no problem: releasing (or clicking) builds it
	int32 Items = 0;             // pieces the plan builds or removes
	int64 Cost = 0;              // negative: money comes back
	int64 CostTrack = 0, CostEarth = 0, CostBridge = 0, CostTunnel = 0;
	int64 Available = 0;
	int64 Info[4] = { 0, 0, 0, 0 };   // platform: houses, people, passenger and mail acceptance points in reach
	TArray<FWbBuildProblem> Problems;
	FString Hint;                // one line: what the pointer does now
	bool bPointerOnLand = false;
	FVector PointerMap = FVector::ZeroVector;   // where the pointer meets the land, map metres
	// Options of the tool in hand.
	bool bBendLate = false;      // track: the slant first, then the straight (the core's bend_late); else the straight first
	bool bFindWay = false;       // build-lead: track: the shape is the core's way round what is in the way (route_track), not the dogleg
	int32 Tracks = 1;            // build-lead: track: 1 single, 2 double (the second line a track over on the left, level with the first)
	int32 SignalEvery = 0;       // build-lead: track: signals laid with it every so many pieces (0: none); double track runs left-handed
	int32 CurveSize = 0;         // night 5 (track): the big curves' size: 0 the widest of three that fits, 1 tight, 2 normal, 3 wide (Shift+T)
	bool bParallel = false;      // night 5 (track): Ctrl held: the drag lays a second track beside the line it runs along
	bool bLevelCrossing = false; // night 5 (track): Alt held: a road is crossed on the level, not bridged
	bool bRoadDirect = false;    // Engine A (night 3): road: Shift held (key 13), the one-corner shape instead of the way round (core 1's route)
	bool bStayLevel = false;     // track: keep the starting level
	bool bGuideway = false;      // track (the decades): a maglev guideway, a network of its own (from 2008)
	int32 PlatformTiles = 5;     // platform: length of a click without a drag
	bool bSignalBoth = false;    // signal: two-way pairs
	int32 LandDelta = 1;         // land: +1 raise, -1 lower
	int32 LandSize = 0;          // land: 0 a corner, 1 the four corners of a tile
	uint8 UpgradeKind = 1;       // upgrade (the decades): wb::RailKind the dragged track becomes (1 wires, 2 high speed, 0 plain again)
	int32 SignalSpacing = 8;     // signal: a dragged row puts one every so many tiles
	double StandingRoomM = 0.0;  // signal: how long a train may be to wait at the signal in hand (0: not known)
	bool bRouteCutShort = false; // track: the route ends before the pointer's node (it cannot be reached exactly)
	int32 CurveM = 0, CurveKmh = 0;   // rail (the decades): the tightest big curve of the plan (8.1): its radius and the speed it allows (0: none)
	int32 CurveNeededM = 0;           // rail (the decades): a bend too tight for its curve: the radius it needs (0: none); CurveM is then the one it would get, if known
	int64 ReadoutCost = 0;       // rail (the decades): the price the interface shows: the plan's, or for a refused kind change what it would cost (0: the tool's own price)
	// Engine A (the building feel, night 3)
	bool bSnapped = false;       // the pointer's node was drawn to existing track (an end, a station's throat, a junction)
	bool bLaying = false;        // a plan handed in is being laid along its route (the construction animation), then submitted
	int32 DepotTurn = 0;         // depot: quarter turns the player gave it (R) on top of the edge nearest the pointer
	int32 RoadClass = 2;         // road: wb::RoadClass the drag lays (2 a street, 3 a main road)
	uint8 RoadStopKind = 1;      // road.stop / road.bay: wb::StationPartKind (1 bus stop, 2 lorry stop, 3 bus bay, 4 lorry bay)
	int32 AirportLayout = 0;     // air.airport: the layout (index into Content::airports; the bar's option); R turns it (DepotTurn)
	// build-lead (quality pass): the line in hand, for the strip, the side profile and the tags (docs/ui/building.md 3.2)
	TArray<FWbBuildPart> Parts;  // in order from the start; empty for tools that are not linear
	TArray<FWbProfilePoint> Profile;   // one point per node of the route
	double LengthM = 0.0;        // along the route
	double StartM = 0.0, EndM = 0.0;   // the rail base at the two ends
	double RiseM = 0.0, FallM = 0.0;   // metres climbed and descended along the way
	int32 SteepestOneIn = 0;     // the steepest stretch as "1 in N" (0: level all the way)
	EWbHeightMode HeightMode = EWbHeightMode::Follow;
	int32 GradeTiles = 1;        // the gradient asked for: 1 = 1 in 8 (the steepest), 2 = 1 in 16, 4 = 1 in 32
	int32 EndNudge = 0;          // metres the player raised (+) or lowered (-) the end with PgUp / PgDn; 0: the tool's choice
	FString Joins;               // how the drag meets what is there: "continues the line", "branches off", "joins the line", or empty
	TArray<FWbBuildFix> Fixes;   // when !bOk: what would build instead, the first is the one to offer
	bool bPlanning = false;      // the newest pointer's plan is still being worked out (the ghost shows the one before)
	// build-lead (night 4): what the player has built with the tools this session, for the guide: plans handed in, by tool
	// (index: uint8(EWbBuildTool)); signals placed; track drags that joined track already there (a branch, a join, a loop).
	int32 Built[32] = {};
	int32 SignalsBuilt = 0;
	int32 JoinsBuilt = 0;
};

/** Engine A: one piece of a plan being laid or lifted, for the sound (a thump per piece, in time with the picture). */
struct FWbLayEvent
{
	FVector MapPos = FVector::ZeroVector;
	float Delay = 0.0f;          // seconds from now
	bool bRemove = false;
};

enum class EWbPickKind : uint8 { None, Track, Platform, Depot, Train };

/** What is under the cursor. */
struct FWbPick
{
	EWbPickKind Kind = EWbPickKind::None;
	int32 TileX = -1, TileY = -1;
	uint32 Id = 0xFFFFFFFFu;     // station id (Platform), depot id (Depot), train id (Train)
	int32 Vehicle = -1;          // Train: which vehicle, 0 = the front
	FVector MapPos = FVector::ZeroVector;
};

UCLASS()
class WAYBILL_API AWbBuild : public AActor
{
	GENERATED_BODY()

public:
	AWbBuild();
	static AWbBuild* Get(const UObject* WorldContext);
	/** Called by the railway once it reads the game's simulation. */
	void Init(AWbRailWorld* InRail);

	void SetTool(EWbBuildTool Tool);
	EWbBuildTool GetTool() const { return State.Tool; }
	/** Esc, right click: a drag in progress is dropped; with no drag the tool is put away. */
	void Cancel();
	const FWbBuildState& GetState() const { return State; }
	void SetBendLate(bool bLate) { State.bBendLate = bLate; bDirty = true; }
	void SetStayLevel(bool bLevel) { State.bStayLevel = bLevel; bDirty = true; }
	void SetPlatformTiles(int32 Tiles) { State.PlatformTiles = FMath::Clamp(Tiles, 1, 24); bDirty = true; }
	void SetSignalBoth(bool bBoth) { State.bSignalBoth = bBoth; bDirty = true; }
	/** build-lead: follow the land, keep level (bridges and tunnels hold the start's height), or no bridges or tunnels (E cycles). */
	void SetHeightMode(EWbHeightMode Mode) { if (State.HeightMode != Mode) { State.HeightMode = Mode; State.bStayLevel = Mode == EWbHeightMode::Level; bDirty = true; } }
	void CycleHeightMode() { SetHeightMode(EWbHeightMode((uint8(State.HeightMode) + 1) % 3)); }
	/** build-lead: raise (+1) or lower (-1) the end of the drag in hand by a metre (PgUp, PgDn); reset when a new drag starts. */
	void NudgeEndLevel(int32 Metres) { if (State.bDragging) { State.EndNudge = FMath::Clamp(State.EndNudge + Metres, -40, 40); bDirty = true; } }
	/** build-lead: the steepest gradient: 1 (1 in 8), 2 (1 in 16), 4 (1 in 32). G cycles. */
	void SetGrade(int32 Tiles) { Tiles = FMath::Clamp(Tiles, 1, 8); if (State.GradeTiles != Tiles) { State.GradeTiles = Tiles; bDirty = true; } }
	void CycleGrade() { SetGrade(State.GradeTiles >= 4 ? 1 : State.GradeTiles * 2); }
	/** build-lead: take fix i of State.Fixes: the plan in hand becomes that one (F takes the first). */
	void ApplyFix(int32 Index = 0);
#define WB_BUILD_APPLYFIX 1
	/** build-lead: the road drag's shape: the way round obstacles (false, the default) or one corner (true). W toggles. */
	void SetRoadDirect(bool bDirect) { if (State.bRoadDirect != bDirect) { State.bRoadDirect = bDirect; bDirty = true; } }
	void ToggleRoadShape() { SetBendLate(!State.bBendLate); }
	/** build-lead (night 4): T: turn the station, depot, stop or airport in hand a quarter (docs/ui/keys.md). */
	void Turn() { State.DepotTurn = (State.DepotTurn + 1) & 3; bDirty = true; }
	/** build-lead: the airport's layout (index into Content::airports). */
	void SetAirportLayout(int32 Layout) { Layout = FMath::Max(Layout, 0); if (State.AirportLayout != Layout) { State.AirportLayout = Layout; bDirty = true; } }
	/** build-lead: the track's shape: 0 straight first, 1 slant first, 2 find a way (round houses and works). W cycles. */
	void SetTrackShape(int32 Shape) { State.bFindWay = Shape == 2; State.bBendLate = Shape == 1; bDirty = true; }
	void CycleTrackShape() { SetTrackShape(State.bFindWay ? 0 : State.bBendLate ? 2 : 1); }
	/** build-lead: single (1) or double (2) track in one drag; signals with it every n pieces (0 none). D and S toggle. */
	void SetTracks(int32 N) { N = FMath::Clamp(N, 1, 2); if (State.Tracks != N) { State.Tracks = N; bDirty = true; } }
	/** Night 5 (track): the curve size, and the next one (Shift+T): widest that fits, tight, normal, wide. */
	void SetCurveSize(int32 N) { N = ((N % 4) + 4) % 4; if (State.CurveSize != N) { State.CurveSize = N; bDirty = true; } }
	void CycleCurveSize() { SetCurveSize(State.CurveSize + 1); }
	void SetSignalEvery(int32 N) { N = FMath::Clamp(N, 0, 64); if (State.SignalEvery != N) { State.SignalEvery = N; bDirty = true; } }   // the road's shape is the track's: straight first or slant first (W)
	/** While true the pointer is not the tool's (it is over a window): no ghost follows it and a press starts nothing. */
	void SetPointerBlocked(bool bBlocked) { bPointerBlocked = bBlocked; }
	/** True while a tool is in hand: the left button is the tool's, not the camera's. */
	bool WantsMouse() const { return State.Tool != EWbBuildTool::None; }
	/** night5 roads tool: a right drag that started on a road with the road tool in hand takes the road up (not the view's turn). */
	bool WantsRightMouse() const { return bRoadRemoveDrag; }
	/** Engine A: true while R turns the thing in hand (a station or a depot) rather than tilting the camera. */
	bool UsesRotateKey() const { return State.Tool == EWbBuildTool::Platform || State.Tool == EWbBuildTool::Depot || State.Tool == EWbBuildTool::RoadStop || State.Tool == EWbBuildTool::RoadDepot || State.Tool == EWbBuildTool::Shipyard || State.Tool == EWbBuildTool::Airport; }
	/**
	 * Engine A: undo the company's last build (the core's undo): its pieces are lifted (or laid again) along their route
	 * with the same animation and sound as building, then the undo is handed in. The interface's Ctrl+Z and its bar's Undo
	 * call this. A refused undo is handed in as it is, so the core's reason reaches the interface.
	 */
	void Undo();
	/** Engine A: the pieces laid or lifted since the last call (the sound plays one per piece, with its delay). */
	bool TakeLayEvents(TArray<FWbLayEvent>& Out) { Out = MoveTemp(LayEvents); LayEvents.Reset(); return Out.Num() > 0; }
	/**
	 * Engine A: whether this build's world side can use a tool of the interface's bar (its id: "track", "station", "road",
	 * "road.stop", "water.canal", "air.airport", ...). The bar dims the tools it says no to. Asked every 30 frames.
	 */
	bool SupportsTool(const FString& Id) const;
	/** Engine A: where the camera's focus key (G) goes: the plan in hand, else the last thing built. */
	bool GetFocus(FVector& OutMap) const;
	/** see (the cutaway): the tiles of the plan in hand (none without one), so the buildings that hide it can be cut down. */
	int32 GetPlanTiles(TArray<FIntPoint>& Out) const;

	/** What is under a point of the screen (pixels), or under the pointer. False when nothing of the railway is. */
	bool Pick(const FVector2D& ScreenPos, FWbPick& Out) const;
	bool PickAtPointer(FWbPick& Out) const;

	/**
	 * A pointer for scripts and recordings, in place of the mouse: it points at a place on the map (it is
	 * put on the screen there and found again through the same ray the mouse takes) and its button is
	 * down or up. Call every frame while it is in use; StopScriptPointer() gives the pointer back.
	 */
	void ScriptPointer(const FVector2D& MapPos, bool bDown);
	void StopScriptPointer() { bScripted = false; }

	/** The price, its split and the problems, drawn next to the pointer by this actor until the interface does. */
	bool bDrawLabels = true;
	/** For the label drawing (AWbBuildHud). */
	bool GetPointerScreen(FVector2D& Out) const { Out = PointerScreen; return bHavePointer; }
	bool IsScripted() const { return bScripted; }
	bool IsButtonDown() const { return bDown; }
	bool HasPointerMoved() const { return bPointerMoved; }
	/** World time (in a recording, the film's): how long the pointer has rested. */
	double SecondsSincePointerMoved() const;

	virtual void Tick(float DeltaTime) override;

private:
	struct FGhostBox { FTransform Xf; FLinearColor Color; };

	bool RayAt(const FVector2D& ScreenPos, FVector& OutOriginMap, FVector& OutDirMap) const;
	bool HitLand(const FVector& OriginMap, const FVector& DirMap, FVector& OutMap) const;
	void ReadKeys();
	void OnUiTool(const FString& Tool, int32 Option);
	void LoadScript(const FString& Path);
	void RunScript(double Seconds);
	void UpdatePlan(bool bPressed, bool bReleased);
	void ClearPlan();
	void BuildGhost();
	void Box(const FVector& A, const FVector& B, double Width, double Thick, const FLinearColor& Color);
	void FlushGhost();
	void UpdateRibbon();
	// Engine A: the view's scale (snapping and the ghost's widths follow it), and laying.
	double MetresPerPixel() const;
	void FinishLaying();

	TWeakObjectPtr<AWbRailWorld> Rail;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Ghost;
	// build-lead: the real art of what the plan builds (a bridge's kit, a tunnel's portals), in the ghost material.
	UPROPERTY() TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> PreviewKits;
	struct FPreviewPiece { FName Id; FTransform Xf; FLinearColor Color; };
	TArray<FPreviewPiece> PreviewPieces;
	bool PreviewPiece(FName Id, const struct FWbRailFrame& Frame, const FLinearColor& Color);
	void FlushPreview();
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GhostMaterial;
	TArray<FGhostBox> Boxes;
	int32 ShownBoxes = 0;
	// The reserved path of the selected train.
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Ribbon;
	uint64 RibbonKey = 0;
	int32 RibbonShown = 0;

	FWbBuildState State;
public:
	struct FPlanData;                 // the core's command and plan in hand (WbBuild.cpp)
	struct FAsyncPlan;                // build-lead: the worker planning the newest drag (WbBuild.cpp)
private:
	TSharedPtr<FPlanData> Plan;
	// build-lead (quality pass): the track drag planned on a worker; a fix's end held while the pointer stays on its node;
	// the line's drawing (structures, contours, snap marks).
	TSharedPtr<FAsyncPlan> Async;
	FIntPoint FixEnd = FIntPoint(MIN_int32, 0), FixEndFor = FIntPoint(MIN_int32, 0);
	FVector2D PressMap = FVector2D::ZeroVector;   // where the drag's button went down (map metres)
	bool bStartOnTrack = false;                   // the drag started on track or road it snapped to (its node stays)
	bool bBuyHouses = false;
	double GhostT0 = 0.0;
	int32 PreviewShown = 0;
	double GhostLineMs = 0.0, GhostContourMs = 0.0;
	bool bContoursPending = false;
	bool bPlatformLengthSet = false;
	bool bPlanIsLoop = false;
	bool bLoopFlip = false;                       // the player took "the loop on the other side"                     // the plan in hand is a passing loop beside a line              // the player chose a platform length ([ ]): a click no longer sizes it to the trains                // contour tiles left to sample: the ghost is built again next frame
	TMap<FIntPoint, TArray<FVector4>> ContourCache;   // a tile's contour lines: (x0, y0, x1, y1), then (height, 0, 0, 0)
	uint32 ContourRevision = 0xFFFFFFFFu;
	double ContourEvery = 0.0;                         // when the ghost's build began (its cost is logged)                      // the player took the "buy the houses" fix for this drag
	void LaunchTrackPlan(const struct FWbTrackAsk& Ask, uint64 Key);
	struct FWbTrackAsk MakeTrackAsk(const FIntPoint& To) const;
	void DrawLine(const FPlanData& D, double RailW, double BedW, const TSet<FIntPoint>& ArcTiles);
	void DrawContours(const TSet<FIntPoint>& Tiles);
	void Slab(const FVector& Center, const FVector& AxisX, const FVector& AxisY, double LX, double LY, double LZ, const FLinearColor& Color);
	void DrawRelaid(const FPlanData& D, double RailW);
	void DrawTwin(const FPlanData& D, double RailW);
	void DrawRoadBand(const FPlanData& D);
	void DrawSignals(const FPlanData& D);
	void DrawSnapMarks();
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	void StartLaying(const TSharedPtr<FPlanData>& Laying);   // Engine A: lay (or lift) the plan along its route, then submit it
	TSharedPtr<FPlanData> LayPlan;    // Engine A: the plan being laid (handed in when the front reaches its end)
	bool bDirty = false;              // an option changed: plan again
	bool bUiBound = false;            // the interface's build bar drives the tool in hand
	bool bPointerBlocked = false;
	bool bHavePointer = false;
	bool bDown = false, bWasDown = false;
	bool bRightWasDown = false;
	bool bRoadEnter = false;   // night5 roads tool: Enter builds the road dragged so far (as a release does)
	bool bRoadRemoveDrag = false, bRoadRightWas = false;   // night5 roads tool: a right drag on a road takes it up
	FIntPoint RoadPressNode = FIntPoint(0, 0);   // night5 roads tool: the road node a road drag snapped to when pressed
	FVector2D PointerScreen = FVector2D::ZeroVector;
	FVector2D FirstPointer = FVector2D(-1.0e9, -1.0e9);
	bool bPointerMoved = false;
	FVector2D LastPointer = FVector2D::ZeroVector;
	double LastPointerMove = 0.0;
	FVector2D RightDownAt = FVector2D::ZeroVector;
	// The drag: where the button went down (node and tile) and where the pointer is now.
	FIntPoint StartNode = FIntPoint(0, 0), EndNode = FIntPoint(0, 0), PlannedTo = FIntPoint(MIN_int32, 0);
	FIntPoint StartTile = FIntPoint(0, 0);
	uint32 PlannedRevision = 0xFFFFFFFFu;
	FIntPoint LastPainted = FIntPoint(MIN_int32, 0);   // land: the corner last raised or lowered in this drag
	double HoldGhost = 0.0;           // seconds the ghost of a submitted plan is still shown (until the track appears)
	// Engine A: the construction animation. The plan's pieces in route order (index into its items -> rank), the front's
	// position in ranks, how long it runs, and the sound's events.
	double LayT = -1.0, LayDur = 0.0, LayFront = -1.0;
	int32 LayCount = 0;
	TMap<int32, int32> LayRank;
	TArray<FWbLayEvent> LayEvents;
	TArray<FVector> LayPlaces;        // each rank's place (dust goes up there as the front passes)
	int32 LayDustNext = 0;
	uint32 LaySubmittedRevision = 0xFFFFFFFFu;
	double LayHold = 0.0;             // after the submit: the laid overlay stays until the track appears (or this runs out)
	FVector LastBuiltAt = FVector::ZeroVector;
	bool bHaveLastBuilt = false;

	// A scripted pointer.
	bool bScripted = false;
	bool bScriptDown = false;
	FVector2D ScriptMap = FVector2D::ZeroVector;
	struct FScriptStep { double At = 0.0, Dur = 0.0; int32 Kind = 0; FVector2D A = FVector2D::ZeroVector, B = FVector2D::ZeroVector; FString Arg; };
	TArray<FScriptStep> Script;
	int32 ScriptNext = 0;
	int32 ScriptActive = INDEX_NONE;
};

/**
 * The price, its split and the plan's problems next to the pointer, and a ring where a scripted pointer
 * is: plain canvas text, until the interface draws them in its own style (AWbBuild::bDrawLabels).
 */
UCLASS()
class WAYBILL_API AWbBuildHud : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};
