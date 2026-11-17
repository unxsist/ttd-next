// The first-game guide (docs/ui/guide.md). A new game leads the player through a first line, one step at a time, in the
// world: one short sentence above the build bar that changes with what the player is doing, the button or key it needs
// lit, markers on the places in the world, done when the player has done it. Then goals to follow or ignore: a passing
// loop, a bus, freight, a ship, an aircraft. And the answers to the questions a new player asks in the moment (how do I
// buy aircraft, what is a shipyard for, how do signals go down). Skippable, hideable, off for good with one switch.
//
// The steps are data (GSteps, GTips below): every sentence is English source text drawn through the translation table
// (WbT, game/Content/Ui/Lang/nl_guide.txt). {A} {B} and the other braces are filled in after translation.

#include "Ui/WbUi.h"
#include "WbCommon.h"
#include "WbAudioEvents.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

#if __has_include("Ui/WbUiLang.h")
#include "Ui/WbUiLang.h"
#define WB_GUIDE_T(x) FString(WbT(x))
#else
#define WB_GUIDE_T(x) FString(x)      // the translation table lands with pass5/interface; English until then
#endif

namespace
{
	/** Where a step points in the world. */
	enum class EGuideWorld : uint8 { None, Towns, TownA, TownB, StationA, StationB, Stations, Train, Industry };

	/** A step's sentence for what the player is doing now. */
	enum class EGuideNow : uint8
	{
		Rest,        // nothing of the step in hand: what to do, with the key that starts it
		InHand,      // the step's tool is in hand: how to use it here
		Window,      // the step's window is open (the depot's): what to click in it
		Edit0,       // a line is being given its stops: none yet
		Edit1,       // one stop
		Edit2,       // two or more: finish it
		Joined,      // the passing loop: track joined at both ends, now the signals
		More,        // the tool still in hand after some was built: carry on
		WindowEngine,// the depot is open and the train has an engine: now what it pulls
		WindowReady, // the train is put together: buy it
		Done,        // said for a moment once the step is done
		Num
	};

	struct FGuideLine { EGuideNow Now; const TCHAR* Text; };

	/** One step. Target: "tool:<id>" or "panel:<id>" (what a click on the card does and the control it lights). */
	struct FGuideStep
	{
		const TCHAR* Id;
		const TCHAR* Chapter;     // "first": the first line; else a goal's name
		const TCHAR* Target;
		const TCHAR* Mode;        // the build mode the step belongs to ("rail" ...): a goal of a mode the world cannot build is left out
		EGuideWorld World;
		TArray<FGuideLine> Lines;
	};

	// ---- the steps, in order ----
	const TArray<FGuideStep>& GuideSteps()
	{
		static const TArray<FGuideStep> Steps = {
			// The first line.
			{ TEXT("track"), TEXT("first"), TEXT("tool:track"), TEXT("rail"), EGuideWorld::Towns, {
				{ EGuideNow::Rest, TEXT("Lay track from {A} to {B}.") },
				{ EGuideNow::InHand, TEXT("Start on the open station ground by the middle of {A} and drag towards {B}. Keep it straight there: the station goes on it.") },
				{ EGuideNow::More, TEXT("Carry on from the end of your track until it reaches {B}. Right-click when it is there.") },
				{ EGuideNow::Done, TEXT("Track laid.") } } },
			{ TEXT("station.a"), TEXT("first"), TEXT("tool:station"), TEXT("rail"), EGuideWorld::TownA, {
				{ EGuideNow::Rest, TEXT("Put a station on your track in {A}.") },
				{ EGuideNow::InHand, TEXT("Point at a straight run of your track by the middle of {A} and click: the station is laid along it.") },
				{ EGuideNow::Done, TEXT("A station in {A}.") } } },
			{ TEXT("station.b"), TEXT("first"), TEXT("tool:station"), TEXT("rail"), EGuideWorld::TownB, {
				{ EGuideNow::Rest, TEXT("Now a station on the track in {B}.") },
				{ EGuideNow::InHand, TEXT("Point at the track in {B} and click. The track has to reach it: lay more first if it does not.") },
				{ EGuideNow::Done, TEXT("Two stations: now somewhere to keep trains.") } } },
			// Night 5 (the first line ended with the train stuck at a gap): the track must join both stations
			// before the guide goes on to the train.
			{ TEXT("join"), TEXT("first"), TEXT("tool:track"), TEXT("rail"), EGuideWorld::Stations, {
				{ EGuideNow::Rest, TEXT("Your track does not join the stations in {A} and {B} yet: lay track across the gap.") },
				{ EGuideNow::InHand, TEXT("Drag from the loose end of your track to the other loose end: the strip says when it joins.") },
				{ EGuideNow::More, TEXT("Still a gap between {A} and {B}: drag from one loose end to the other.") },
				{ EGuideNow::Done, TEXT("The track joins both stations.") } } },
			{ TEXT("depot"), TEXT("first"), TEXT("tool:depot"), TEXT("rail"), EGuideWorld::StationA, {
				{ EGuideNow::Rest, TEXT("Build a depot beside the track: trains are bought there.") },
				{ EGuideNow::InHand, TEXT("Point just beside the track and click; the door faces the track. {turn} turns it.") },
				{ EGuideNow::Done, TEXT("Depot built.") } } },
			{ TEXT("buy"), TEXT("first"), TEXT("panel:vehicles"), TEXT("rail"), EGuideWorld::None, {
				{ EGuideNow::Rest, TEXT("Buy a train: open the depot.") },
				{ EGuideNow::Window, TEXT("Click an engine: it pulls the train.") },
				{ EGuideNow::WindowEngine, TEXT("Now add a few coaches: they carry the people.") },
				{ EGuideNow::WindowReady, TEXT("Click Buy, or add another coach first. Then you choose where it runs.") } } },
			{ TEXT("line"), TEXT("first"), TEXT("panel:lines"), TEXT("rail"), EGuideWorld::Stations, {
				{ EGuideNow::Rest, TEXT("Give the train its stops: open Lines and pick the two stations.") },
				{ EGuideNow::Edit0, TEXT("Click your station in {A}.") },
				{ EGuideNow::Edit1, TEXT("Now click your station in {B}.") },
				{ EGuideNow::Edit2, TEXT("Press Enter: the train is built and sets off.") },
				{ EGuideNow::Done, TEXT("Your train is on its way.") } } },
			{ TEXT("earn"), TEXT("first"), TEXT(""), TEXT("rail"), EGuideWorld::Train, {
				{ EGuideNow::Rest, TEXT("Your train is on its way. {follow} follows it; the money it earns shows in the top bar.") },
				{ EGuideNow::Done, TEXT("Your first line earns money. Well done.") } } },
			// Goals: follow or ignore.
			{ TEXT("loop"), TEXT("Passing loop"), TEXT("tool:track"), TEXT("rail"), EGuideWorld::None, {
				{ EGuideNow::Rest, TEXT("For two trains on one line, lay a second track beside it, joined at both ends.") },
				{ EGuideNow::InHand, TEXT("Start the drag on your line and end it on your line further on: the track joins where it is lit.") },
				{ EGuideNow::Done, TEXT("The loop is in: now the signals.") } } },
			{ TEXT("signals"), TEXT("Passing loop"), TEXT("tool:signal"), TEXT("rail"), EGuideWorld::None, {
				{ EGuideNow::Rest, TEXT("Put signals on both tracks of the loop, so trains wait there for each other.") },
				{ EGuideNow::InHand, TEXT("Click the track to put a signal, or drag along it for a row. Trains stop at a red one.") },
				{ EGuideNow::Done, TEXT("Signals up: two trains can share the line now.") } } },
			{ TEXT("bus.stops"), TEXT("A bus"), TEXT("tool:road.stop"), TEXT("road"), EGuideWorld::TownA, {
				{ EGuideNow::Rest, TEXT("Buses bring people to your station: put two bus stops on the streets of {A}.") },
				{ EGuideNow::InHand, TEXT("Click a street: one stop by your station, one across town.") } } },
			{ TEXT("bus.depot"), TEXT("A bus"), TEXT("tool:road.depot"), TEXT("road"), EGuideWorld::TownA, {
				{ EGuideNow::Rest, TEXT("Build a road depot beside a street: buses are bought there.") },
				{ EGuideNow::InHand, TEXT("Point just beside a street and click; the door faces the street. {turn} turns it.") } } },
			{ TEXT("bus.buy"), TEXT("A bus"), TEXT("panel:vehicles"), TEXT("road"), EGuideWorld::None, {
				{ EGuideNow::Rest, TEXT("Buy a bus in the road depot and click its two stops.") },
				{ EGuideNow::Window, TEXT("Pick a bus and click Buy, then click its two stops.") },
				{ EGuideNow::Edit0, TEXT("Click the first bus stop.") },
				{ EGuideNow::Edit1, TEXT("Now click the other bus stop.") },
				{ EGuideNow::Edit2, TEXT("Press Enter: the bus sets off.") },
				{ EGuideNow::Done, TEXT("Your first bus runs.") } } },
			{ TEXT("freight"), TEXT("Freight"), TEXT("tool:station"), TEXT("rail"), EGuideWorld::Industry, {
				{ EGuideNow::Rest, TEXT("Freight pays well: a station beside {I}, track to where its goods are used, and wagons.") },
				{ EGuideNow::InHand, TEXT("Put the station close to {I}: the strip says what it reaches.") },
				{ EGuideNow::Done, TEXT("Your first freight runs.") } } },
			{ TEXT("ship.quays"), TEXT("A ship"), TEXT("tool:water.quay"), TEXT("water"), EGuideWorld::None, {
				{ EGuideNow::Rest, TEXT("Ships stop at quays: build one on the shore at each end of a route over water.") },
				{ EGuideNow::InHand, TEXT("Click the shore where land meets water. Ships load and unload at quays.") } } },
			{ TEXT("ship.yard"), TEXT("A ship"), TEXT("tool:water.shipyard"), TEXT("water"), EGuideWorld::None, {
				{ EGuideNow::Rest, TEXT("A shipyard is where ships are bought: build one on the water near your quays.") },
				{ EGuideNow::InHand, TEXT("Click open water by the shore. Ships are built here; they stop at quays, not here.") } } },
			{ TEXT("ship.buy"), TEXT("A ship"), TEXT("panel:vehicles"), TEXT("water"), EGuideWorld::None, {
				{ EGuideNow::Rest, TEXT("Buy a ship at the shipyard and click its two quays.") },
				{ EGuideNow::Window, TEXT("Pick a ship and click Buy, then click its two quays.") },
				{ EGuideNow::Edit0, TEXT("Click the first quay.") },
				{ EGuideNow::Edit1, TEXT("Now click the other quay.") },
				{ EGuideNow::Edit2, TEXT("Press Enter: the ship sets off.") },
				{ EGuideNow::Done, TEXT("Your first ship sails.") } } },
			{ TEXT("air.ports"), TEXT("An aircraft"), TEXT("tool:air.airport"), TEXT("air"), EGuideWorld::Towns, {
				{ EGuideNow::Rest, TEXT("Aircraft fly between airports: build one beside each of two towns far apart.") },
				{ EGuideNow::InHand, TEXT("Find flat open land beside a town and click. {option} changes the size, {turn} turns it.") } } },
			{ TEXT("air.buy"), TEXT("An aircraft"), TEXT("panel:vehicles"), TEXT("air"), EGuideWorld::None, {
				{ EGuideNow::Rest, TEXT("Aircraft are bought at an airport: open it and pick one.") },
				{ EGuideNow::Window, TEXT("Pick an aircraft and click Buy, then click the two airports.") },
				{ EGuideNow::Edit0, TEXT("Click the first airport.") },
				{ EGuideNow::Edit1, TEXT("Now click the other airport.") },
				{ EGuideNow::Edit2, TEXT("Press Enter: the aircraft takes off.") },
				{ EGuideNow::Done, TEXT("Your first aircraft flies.") } } },
		};
		return Steps;
	}

	/** The answers to what a new player asks in the moment: shown while their tool is in hand (or their state holds), once. */
	struct FGuideTip { const TCHAR* Id; const TCHAR* Tool; const TCHAR* Text; };
	const TArray<FGuideTip>& GuideTips()
	{
		static const TArray<FGuideTip> Tips = {
			{ TEXT("tip.signal"), TEXT("signal"), TEXT("Click the track to put a signal, or drag along it for a row. A train waits at a red signal until the track ahead is clear.") },
			{ TEXT("tip.station"), TEXT("station"), TEXT("Point at a straight piece of your track: the station is laid along it. On open ground {turn} turns it.") },
			{ TEXT("tip.depot"), TEXT("depot"), TEXT("Point just beside the track: the depot's door faces it. {turn} turns it.") },
			{ TEXT("tip.quay"), TEXT("water.quay"), TEXT("A quay is a ship's stop, where it loads and unloads. A route needs a quay at each end.") },
			{ TEXT("tip.shipyard"), TEXT("water.shipyard"), TEXT("A shipyard is where ships are built and bought, like a depot. Ships do not stop there: they stop at quays.") },
			{ TEXT("tip.airport"), TEXT("air.airport"), TEXT("After building, click the airport to buy aircraft there. A route needs two airports.") },
			{ TEXT("tip.airbuy"), TEXT("@airport"), TEXT("Your airport is built. Aircraft are bought there: click it, or {buy} in Air.") },
			{ TEXT("tip.roadstop"), TEXT("road.stop"), TEXT("Bus stops go on a street. Two stops and a road depot make a bus line.") },
		};
		return Tips;
	}

	FString GuideFile() { return FPaths::ProjectSavedDir() / TEXT("Ui") / TEXT("guide.txt"); }
}

/** The guide's own state: what was skipped, what is hidden, the towns it chose. */
struct FWbGuide
{
	bool bLoaded = false, bOff = false, bHidden = false, bFinished = false;
	bool bSawFirst = false;             // the guide led this game's first line: only then do the goals follow (a loaded showcase stays quiet)
	FString Game;                       // the game the skips belong to (company and towns)
	TSet<FString> Skipped, Seen;        // steps skipped in this game; tips put away for good
	FString TownA, TownB;               // town ids (Model.Towns, the things' OpenKey)
	FString IndustryId, LoggedTowns;
	int32 LoopBase = -1, SignalBase = -1;     // the counters when the passing loop's goals began: only what is built after counts
	int32 Step = -2;                    // the step shown last frame (-2: none yet)
	FString DoneText;                   // the step just finished, said for a moment
	double DoneAt = -100.0;
	FString Tip;                        // the tip shown now
	struct FMarker { FVector Anchor; FVector2f MapPos; FString Label; uint32 Thing = 0; FString Name; };
	TArray<FMarker> Markers;            // this frame's places in the world
	bool bPath = false;                 // draw the way from the first marker to the second (the track step)

	void Load()
	{
		bLoaded = true;
		TArray<FString> Lines;
		if (!FFileHelper::LoadFileToStringArray(Lines, *GuideFile())) { return; }
		for (const FString& L : Lines)
		{
			FString K, V;
			if (!L.Split(TEXT("="), &K, &V)) { continue; }
			if (K == TEXT("off")) { bOff = V == TEXT("1"); }
			else if (K == TEXT("hidden")) { bHidden = V == TEXT("1"); }
			else if (K == TEXT("sawfirst")) { bSawFirst = V == TEXT("1"); }
			else if (K == TEXT("game")) { Game = V; }
			else if (K == TEXT("skip")) { Skipped.Add(V); }
			else if (K == TEXT("seen")) { Seen.Add(V); }
		}
	}
	void Save() const
	{
		FString S = FString::Printf(TEXT("off=%d\nhidden=%d\nsawfirst=%d\ngame=%s\n"), bOff ? 1 : 0, bHidden ? 1 : 0, bSawFirst ? 1 : 0, *Game);
		for (const FString& K : Skipped) { S += TEXT("skip=") + K + TEXT("\n"); }
		for (const FString& K : Seen) { S += TEXT("seen=") + K + TEXT("\n"); }
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(GuideFile()), true);
		FFileHelper::SaveStringToFile(S, *GuideFile());
	}
};

namespace
{
	/** What the guide knows about the company this frame. */
	struct FGuideCtx
	{
		int32 RailStations = 0, BusStops = 0, Quays = 0, Airports = 0;
		int32 RailDepots = 0, RoadDepots = 0, Shipyards = 0;
		int32 RailVehicles = 0;
		bool bRailLine = false, bRailRuns = false, bRailEarns = false;
		bool bBusRuns = false, bFreightRuns = false, bShipRuns = false, bAirRuns = false;
		FString StationA, StationB;     // the first two rail stations (ids), for the markers
		FString TownOfA, TownOfB;       // their towns
	};

	template <typename TSettings> bool GuideSettingOn(const TSettings& Set)
	{
		if constexpr (requires { Set.bGuide; }) { return Set.bGuide; } else { return true; }
	}
	/** interface's "Show the gap" (EWbAct::ShowGap, night 4): the camera flies to the loose ends; before it lands, the train's window. */
	template <typename E> void GuideShowGap(FWbUi& Ui, const FString& VehicleId)
	{
		if constexpr (requires { E::ShowGap; }) { FWbUiAction A; A.Type = E::ShowGap; A.A = VehicleId; Ui.Act(A); }
		else { Ui.Open(TEXT("vehicle"), VehicleId); }
	}
	template <typename TSettings> void GuideSettingSet(TSettings& Set, bool bOn)
	{
		if constexpr (requires { Set.bGuide; }) { Set.bGuide = bOn; }
	}
}

bool FWbUi::GuideOn() const
{
	return GuideSettingOn(Set) && !(Guide.IsValid() && Guide->bOff);
}

FString FWbUi::GuideStepId() const
{
	if (!Guide.IsValid() || !GuideOn()) { return TEXT("none"); }
	if (!Guide->Tip.IsEmpty()) { return TEXT("tip:") + Guide->Tip; }
	return GuideSteps().IsValidIndex(Guide->Step) ? FString(GuideSteps()[Guide->Step].Id) : FString(TEXT("none"));
}

void FWbUi::SetGuideOn(bool bOn)
{
	if (!Guide.IsValid()) { Guide = MakeShared<FWbGuide>(); Guide->Load(); }
	Guide->bOff = !bOn;
	Guide->bHidden = false;
	if (bOn) { Guide->Skipped.Reset(); Guide->Seen.Reset(); Guide->bFinished = false; }
	Guide->Save();
	GuideSettingSet(Set, bOn);
	SettingsChanged(4);
}

void FWbUi::DrawGuideWorld()
{
	// The places the step is about: a ring on the ground that breathes, a chip over the town's own label, and the way from
	// one town to the other while track is to be laid. Off screen: an accent chip at the edge that takes the camera there.
	if (!Guide.IsValid() || !Project || bDemand || !bWorldLabels) { return; }
	FWbGuide& G = *Guide;
	if (G.Markers.Num() == 0 || G.bHidden || G.bOff) { return; }
	const float Pulse = 0.5f + 0.5f * FMath::Sin(float(Now) * 3.2f);
	const FWbFont F = FWbFont::W(600, 12.0f);
	TArray<FVector2f, TInlineAllocator<4>> Feet;
	TArray<bool, TInlineAllocator<4>> On;
	for (const FWbGuide::FMarker& M : G.Markers)
	{
		FVector2f Foot;
		const bool bFront = Project(M.Anchor, Foot);
		On.Add(bFront && Foot.X > 8.0f && Foot.X < W - 8.0f && Foot.Y > TopH && Foot.Y < DockTop);
		Feet.Add(Foot);
	}
	// The way between the first two, dashed, under the rest.
	if (G.bPath && G.Markers.Num() >= 2 && On[0] && On[1])
	{
		const FVector2f A = Feet[0], B = Feet[1];
		const float Len = FVector2f::Distance(A, B);
		const FVector2f Dir = (B - A) / FMath::Max(Len, 1.0f);
		const float Shift = FMath::Fmod(float(Now) * 24.0f, 18.0f);
		for (float S = 26.0f + Shift; S + 10.0f < Len - 26.0f; S += 18.0f)
		{
			const FVector2f P0 = A + Dir * S, P1 = A + Dir * (S + 10.0f);
			D.Lines({ P0, P1 }, P->EdgeLo.MulA(0.6f), 4.0f);
			D.Lines({ P0, P1 }, P->Accent.MulA(0.9f), 2.0f);
		}
	}
	for (int32 i = 0; i < G.Markers.Num(); ++i)
	{
		const FWbGuide::FMarker& M = G.Markers[i];
		const FVector2f Foot(FMath::RoundToFloat(Feet[i].X), FMath::RoundToFloat(Feet[i].Y));
		if (!On[i])
		{
			// At the screen's edge, on the line from the middle of the view to the place: a click goes there.
			const FVector2f C(W * 0.5f, TopH + (DockTop - TopH) * 0.5f);
			FVector2f Dir = Feet[i] - C;
			if (Dir.SizeSquared() < 1.0f) { continue; }
			const FString EdgeLabel = M.Name.IsEmpty() || M.Label.Contains(M.Name) ? M.Label : M.Label + TEXT(" \u00B7 ") + M.Name;
			const float Tw = D.TextW(EdgeLabel, F);
			const float Cw = FMath::CeilToFloat(8.0f + 12.0f + 6.0f + Tw + 10.0f);
			const FWbRect Box(16.0f + Cw * 0.5f, TopH + 24.0f, W - 32.0f - Cw, CardsTop - 120.0f - TopH - 24.0f);
			float Tmax = TNumericLimits<float>::Max();
			if (Dir.X > 0.0f) { Tmax = FMath::Min(Tmax, (Box.R() - C.X) / Dir.X); } else if (Dir.X < 0.0f) { Tmax = FMath::Min(Tmax, (Box.X - C.X) / Dir.X); }
			if (Dir.Y > 0.0f) { Tmax = FMath::Min(Tmax, (Box.B() - C.Y) / Dir.Y); } else if (Dir.Y < 0.0f) { Tmax = FMath::Min(Tmax, (Box.Y - C.Y) / Dir.Y); }
			const FVector2f At = C + Dir * Tmax;
			Dir = Dir.GetSafeNormal();
			const FWbRect R(FMath::RoundToFloat(At.X - Cw * 0.5f), FMath::RoundToFloat(At.Y - 13.0f), Cw, 26.0f);
			const uint32 Id = MakeId(MakeId(TEXT("guide.edge")), uint32(i));
			BeginSurface(Id, R);
			bool bHover = false;
			const bool bClicked = Click(Id, R, &bHover);
			for (const FWbShadowLayer& L : P->Shadow) { D.Shadow(R, L, 13.0f); }
			D.Fill(R, P->Accent.MulA(bHover ? 1.0f : 0.92f), 13.0f);
			// The arrow, pointing the way.
			const FVector2f Ac(R.X + 14.0f, R.Y + 13.0f), Side(-Dir.Y, Dir.X);
			D.Lines({ Ac - Dir * 3.0f + Side * 4.5f, Ac + Dir * 4.5f, Ac - Dir * 3.0f - Side * 4.5f }, P->TextOnAccent, 2.0f);
			D.TextBox(R.X + 26.0f, R.Y + 3.0f, 20.0f, EdgeLabel, F, P->TextOnAccent);
			if (bHover) { Tip(R, FWbTip{ EdgeLabel, FString(), WB_GUIDE_T(TEXT("Click to go there.")) }); }
			if (bClicked && OnGoTo) { OnGoTo(M.MapPos); }
			EndSurface();
			continue;
		}
		// A ring on the ground that breathes, then a chip above where the place's own label stands.
		const float Rr = 12.0f + 6.0f * Pulse;
		D.Stroke(FWbRect(Foot.X - Rr - 1.0f, Foot.Y - Rr - 1.0f, 2.0f * Rr + 2.0f, 2.0f * Rr + 2.0f), P->EdgeLo.MulA(0.5f), Rr + 1.0f, 3.0f, false);
		D.Stroke(FWbRect(Foot.X - Rr, Foot.Y - Rr, 2.0f * Rr, 2.0f * Rr), P->Accent.MulA(0.55f + 0.45f * (1.0f - Pulse)), Rr, 2.0f, false);
		const float Tw = D.TextW(M.Label, F);
		const float Cw = FMath::CeilToFloat(10.0f + Tw + 10.0f);
		const float Lift = M.Thing != 0 && LabelShown(M.Thing) ? 30.0f + 8.0f : 12.0f;     // above the place's own label when it shows
		const FWbRect R(FMath::RoundToFloat(Foot.X - Cw * 0.5f), FMath::RoundToFloat(Foot.Y - Lift - 22.0f - 2.0f * Pulse), Cw, 22.0f);
		D.Shadow(R, FWbShadowLayer{ 0.0f, 2.0f, 8.0f, FWbCol(0, 0, 0, 0.35f) }, 4.0f);
		D.Fill(R, P->Accent, 4.0f);
		// The notch under it, pointing down at the place.
		const float Nx = R.X + R.W * 0.5f;
		D.Lines({ FVector2f(Nx - 5.0f, R.B() - 0.5f), FVector2f(Nx, R.B() + 4.5f), FVector2f(Nx + 5.0f, R.B() - 0.5f) }, P->Accent, 2.0f);
		D.TextBox(R.X + 10.0f, R.Y + 1.0f, 20.0f, M.Label, F, P->TextOnAccent);
	}
}

void FWbUi::DrawGuide(float BarTop)
{
	GuideRect = FWbRect();      // night 5: set where the card or its chip is drawn (part of the bottom band)
	if (!Guide.IsValid()) { Guide = MakeShared<FWbGuide>(); }
	FWbGuide& G = *Guide;
	if (!G.bLoaded) { G.Load(); }
	G.Markers.Reset();
	G.bPath = false;
	if (!Model.bFromSimulation || !GuideOn()) { return; }

	// ---- the game the skips belong to: a new company or another map starts the guide again ----
	const FString Game = Model.Company.Name + TEXT("|") + FString::FromInt(Model.Towns.Num()) + TEXT("|") + (Model.Towns.Num() > 0 ? Model.Towns[0].Id : FString());
	if (Game != G.Game)
	{
		G.Game = Game; G.bSawFirst = false; G.LoopBase = G.SignalBase = -1; G.Skipped.Reset(); G.bHidden = false; G.bFinished = false; G.TownA.Reset(); G.TownB.Reset(); G.IndustryId.Reset(); G.Step = -2;
		G.Save();
	}

	// ---- what the company has ----
	FGuideCtx C;
	for (const FWbVmStation& St : Model.Stations)
	{
		if (St.Platforms > 0)
		{
			++C.RailStations;
			if (C.StationA.IsEmpty()) { C.StationA = St.Id; C.TownOfA = St.Town; }
			else if (C.StationB.IsEmpty()) { C.StationB = St.Id; C.TownOfB = St.Town; }
		}
		for (const TPair<uint8, int32>& Pt : St.Parts)
		{
			if (Pt.Key == 1 || Pt.Key == 3) { C.BusStops += Pt.Value; }
			if (Pt.Key == 5) { C.Quays += Pt.Value; }
			if (Pt.Key == 6) { C.Airports += Pt.Value; }
		}
	}
	for (const FWbVmDepot& Dp : Model.Depots) { C.RailDepots += Dp.Mode == 0; C.RoadDepots += Dp.Mode == 1; C.Shipyards += Dp.Mode == 2; }
	for (const FWbVmLine& L : Model.Lines)
	{
		const bool bTwo = L.StopIds.Num() >= 2, bRuns = bTwo && L.Vehicles > 0;
		if (L.Mode == TEXT("rail")) { C.bRailLine |= bTwo; C.bRailRuns |= bRuns; C.bRailEarns |= bRuns && (L.Income > 0 || L.IncomeLast > 0 || L.CarriedLast > 0); C.RailVehicles += L.Vehicles; }
		if (L.Mode == TEXT("road")) { C.bBusRuns |= bRuns && L.Freight.Num() == 0; }
		if (L.Mode == TEXT("water")) { C.bShipRuns |= bRuns; }
		if (L.Mode == TEXT("air")) { C.bAirRuns |= bRuns; }
		if (bRuns && L.Freight.Num() > 0 && (L.Mode == TEXT("rail") || L.Mode == TEXT("road"))) { C.bFreightRuns = true; }
	}
	C.bRailEarns |= C.bRailRuns && Model.Company.Total.Income > 0;
	const FWbVmLine* Editing = LineEdit.IsEmpty() ? nullptr : Model.Line(LineEdit);
	const int32 TrackBuilt = GuideBuilt[1];

	// ---- the towns it is about: the one in view and a good neighbour, or the towns of the first stations ----
	auto TownThing = [&](const FString& TownId) -> const FWbWorldThing* { for (const FWbWorldThing& T : Things) { if (T.Type == 0 && T.OpenKey == TownId) { return &T; } } return nullptr; };
	auto TownName = [&](const FString& TownId) -> FString { for (const FWbVmTown& T : Model.Towns) { if (T.Id == TownId) { return T.Name; } } return FString(); };
	if (!C.TownOfA.IsEmpty()) { G.TownA = C.TownOfA; }
	if (!C.TownOfB.IsEmpty() && C.TownOfB != G.TownA) { G.TownB = C.TownOfB; }
	if ((G.TownA.IsEmpty() || G.TownB.IsEmpty() || G.TownA == G.TownB) && Model.Towns.Num() >= 2 && Things.Num() > 0)
	{
		FVector2f View = FVector2f::ZeroVector;
		for (const FVector2f& V : Mini.View) { View += V; }
		View = Mini.View.Num() > 0 ? View / float(Mini.View.Num()) : Mini.SizeM * 0.5f;
		const FWbWorldThing* A = G.TownA.IsEmpty() ? nullptr : TownThing(G.TownA);
		if (!A)
		{
			float Best = TNumericLimits<float>::Max();
			for (const FWbWorldThing& T : Things) { if (T.Type == 0) { const float Dd = FVector2f::DistSquared(T.MapPos, View); if (Dd < Best) { Best = Dd; A = &T; } } }
		}
		if (A)
		{
			G.TownA = A->OpenKey;
			// A neighbour about two and a half kilometres away, the bigger the better; else the nearest.
			const FWbWorldThing* B = nullptr;
			float BestScore = -1.0f;
			for (const FWbWorldThing& T : Things)
			{
				if (T.Type != 0 || T.OpenKey == A->OpenKey) { continue; }
				const float Dm = FVector2f::Distance(T.MapPos, A->MapPos);
				int32 Pop = 1;
				if (const FWbVmTown* Tw = Model.Town(T.OpenKey); Tw && Tw->Id == T.OpenKey) { Pop = FMath::Max(Tw->Population, 1); }
				const float Fit = FMath::Exp(-FMath::Square((Dm - 2500.0f) / 1600.0f));
				const float Score = Dm < 700.0f ? 0.0001f / FMath::Max(Dm, 1.0f) : FMath::Sqrt(float(Pop)) * Fit + 0.001f / FMath::Max(Dm, 1.0f);
				if (Score > BestScore) { BestScore = Score; B = &T; }
			}
			if (B) { G.TownB = B->OpenKey; }
		}
	}
	const FString NameA = TownName(G.TownA), NameB = TownName(G.TownB);
	if (G.TownA + G.TownB != G.LoggedTowns)
	{
		G.LoggedTowns = G.TownA + G.TownB;
		const FWbWorldThing* La = TownThing(G.TownA); const FWbWorldThing* Lb = TownThing(G.TownB);
		UE_LOG(LogWb, Log, TEXT("WbGuide: towns %s (%.0f, %.0f) and %s (%.0f, %.0f)"), *NameA, La ? La->MapPos.X : -1.0f, La ? La->MapPos.Y : -1.0f, *NameB, Lb ? Lb->MapPos.X : -1.0f, Lb ? Lb->MapPos.Y : -1.0f);
	}

	// ---- which steps the world can do: a goal of a mode with no tool on the bar is left out ----
	auto HasTool = [&](const FString& Id) { for (const FWbVmTool& T : Model.Tools) { if (T.Id == Id) { return T.bReady; } } return false; };
	auto Done = [&](const FString& Id) -> bool
	{
		if (Id == TEXT("track")) { return (TrackBuilt > 0 && Tool != TEXT("track")) || C.RailStations >= 1 || C.bRailLine; }
		if (Id == TEXT("station.a")) { return C.RailStations >= 1 || C.bRailLine; }
		if (Id == TEXT("station.b")) { return C.RailStations >= 2 || C.bRailLine; }
		if (Id == TEXT("depot")) { return C.RailDepots >= 1 || C.RailVehicles > 0; }
		if (Id == TEXT("buy")) { return C.RailVehicles > 0 || (Editing && Editing->Mode == TEXT("rail")); }
		if (Id == TEXT("join")) { return GuideRailJoin != 0 || C.bRailEarns; }
		if (Id == TEXT("line")) { return C.bRailRuns && GuideRailJoin != 0; }
		if (Id == TEXT("earn")) { return C.bRailEarns; }
		if (Id == TEXT("loop")) { return G.LoopBase >= 0 && GuideLoopDrags - G.LoopBase >= 1; }
		if (Id == TEXT("signals")) { return G.SignalBase >= 0 && FMath::Max(GuideSignals, 0) - G.SignalBase >= 2; }
		if (Id == TEXT("bus.stops")) { return C.BusStops >= 2 || C.bBusRuns; }
		if (Id == TEXT("bus.depot")) { return C.RoadDepots >= 1 || C.bBusRuns; }
		if (Id == TEXT("bus.buy")) { return C.bBusRuns; }
		if (Id == TEXT("freight")) { return C.bFreightRuns; }
		if (Id == TEXT("ship.quays")) { return C.Quays >= 2 || C.bShipRuns; }
		if (Id == TEXT("ship.yard")) { return C.Shipyards >= 1 || C.bShipRuns; }
		if (Id == TEXT("ship.buy")) { return C.bShipRuns; }
		if (Id == TEXT("air.ports")) { return C.Airports >= 2 || C.bAirRuns; }
		if (Id == TEXT("air.buy")) { return C.bAirRuns; }
		return true;
	};
	const TArray<FGuideStep>& Steps = GuideSteps();
	int32 Cur = INDEX_NONE, Of = 0, Nth = 0;
	FString Chapter;
	for (int32 i = 0; i < Steps.Num(); ++i)
	{
		const FGuideStep& S = Steps[i];
		const FString Tgt(S.Target);
		if (Tgt.StartsWith(TEXT("tool:")) && !HasTool(Tgt.Mid(5))) { continue; }
		if (FCString::Strcmp(S.Id, TEXT("signals")) == 0 && GuideSignals < 0 && !HasTool(TEXT("signal"))) { continue; }
		if (Cur == INDEX_NONE && !Done(S.Id) && !G.Skipped.Contains(S.Id))
		{
			if (FCString::Strcmp(S.Chapter, TEXT("first")) != 0 && !G.bSawFirst) { break; }     // goals only after a first line the guide led
			// A goal waits for the first line (its chapter starts once "earn" is behind).
			Cur = i; Chapter = S.Chapter;
		}
	}
	// "1 of 7" counts the steps of the chapter shown.
	if (Cur != INDEX_NONE)
	{
		for (int32 i = 0; i < Steps.Num(); ++i)
		{
			if (Chapter != Steps[i].Chapter) { continue; }
			const FString Tgt(Steps[i].Target);
			if (Tgt.StartsWith(TEXT("tool:")) && !HasTool(Tgt.Mid(5))) { continue; }
			++Of;
			if (i <= Cur) { Nth = Of; }
		}
	}
	// A step that finished: said for a moment, with a tick.
	if (G.Step >= 0 && G.Step != Cur && Steps.IsValidIndex(G.Step) && Done(Steps[G.Step].Id) && !G.Skipped.Contains(Steps[G.Step].Id))
	{
		G.DoneAt = Now;
		G.DoneText = WB_GUIDE_T(TEXT("Done."));
		for (const FGuideLine& L : Steps[G.Step].Lines) { if (L.Now == EGuideNow::Done) { G.DoneText = WB_GUIDE_T(L.Text); } }
		WbAudio::Ui(EWbSound::Confirm);   // sound
	}
	if (Cur == INDEX_NONE && G.Step >= 0 && !G.bFinished) { G.bFinished = true; }
	const FGuideStep* S0 = Steps.IsValidIndex(Cur) ? &Steps[Cur] : nullptr;
	G.Step = Cur;
	if (S0 && FCString::Strcmp(S0->Chapter, TEXT("first")) == 0 && !G.bSawFirst) { G.bSawFirst = true; G.Save(); }
	if (S0 && FCString::Strcmp(S0->Id, TEXT("loop")) == 0 && G.LoopBase < 0) { G.LoopBase = GuideLoopDrags; }
	if (S0 && FCString::Strcmp(S0->Id, TEXT("signals")) == 0 && G.SignalBase < 0) { G.SignalBase = FMath::Max(GuideSignals, 0); }

	// ---- the sentence for now ----
	FString Text, Key, Do, Kicker;
	const FGuideStep* S = Steps.IsValidIndex(Cur) ? &Steps[Cur] : nullptr;
	EGuideNow Now_ = EGuideNow::Rest;
	FString Lit;        // the control to light: a Mark name
	if (S)
	{
		const FString Tgt(S->Target);
		const FString ToolId = Tgt.StartsWith(TEXT("tool:")) ? Tgt.Mid(5) : FString();
		bool bWindow = false;
		for (const FWbWindow& Win : Windows) { bWindow |= !Win.bClosing && Win.Kind == TEXT("depot"); }
		if (Editing && (Tgt == TEXT("panel:vehicles") || FCString::Strcmp(S->Id, TEXT("line")) == 0))
		{
			Now_ = Editing->StopIds.Num() == 0 ? EGuideNow::Edit0 : Editing->StopIds.Num() == 1 ? EGuideNow::Edit1 : EGuideNow::Edit2;
		}
		else if (!ToolId.IsEmpty() && Tool == ToolId) { Now_ = FCString::Strcmp(S->Id, TEXT("track")) == 0 && TrackBuilt > 0 ? EGuideNow::More : EGuideNow::InHand; }
		else if (Tgt == TEXT("panel:vehicles") && bWindow)
		{
			// The train being put together: an engine first, then what it pulls, then Buy.
			bool bEngine = false;
			int32 Coaches = 0;
			for (int32 Ty : Draft) { if (const FWbVmStock* St = Model.StockOf(Ty)) { bEngine |= St->bCanLead; Coaches += St->Role == TEXT("coach") || (St->Role == TEXT("wagon") && FCString::Strcmp(S->Id, TEXT("buy")) != 0) ? 1 : 0; } }
			const bool bRail = FCString::Strcmp(S->Id, TEXT("buy")) == 0;
			Now_ = !bEngine ? EGuideNow::Window : (Coaches >= 2 || !bRail) ? EGuideNow::WindowReady : EGuideNow::WindowEngine;
		}
		const FGuideLine* Line = nullptr;
		for (const FGuideLine& L : S->Lines) { if (L.Now == Now_) { Line = &L; } }
		if (!Line && (Now_ == EGuideNow::WindowEngine || Now_ == EGuideNow::WindowReady)) { for (const FGuideLine& L : S->Lines) { if (L.Now == EGuideNow::Window) { Line = &L; } } }
		if (!Line && Now_ == EGuideNow::More) { for (const FGuideLine& L : S->Lines) { if (L.Now == EGuideNow::InHand) { Line = &L; } } }
		if (!Line) { for (const FGuideLine& L : S->Lines) { if (L.Now == EGuideNow::Rest) { Line = &L; } } Now_ = Line ? EGuideNow::Rest : Now_; }
		Text = Line ? WB_GUIDE_T(Line->Text) : FString();
		// What a click on the card does, the key it shows, and the control it lights. A tool of another mode: its mode first.
		if (!ToolId.IsEmpty() && Now_ == EGuideNow::Rest)
		{
			int32 Idx = INDEX_NONE;
			for (int32 i = 0; i < Model.Tools.Num(); ++i) { if (Model.Tools[i].Id == ToolId) { Idx = i; } }
			const FString Mode = Idx != INDEX_NONE ? Model.Tools[Idx].Mode : FString(TEXT("rail"));
			if (Mode != BuildMode && Mode != TEXT("shared")) { Lit = TEXT("mode:") + Mode; Key = KeyText(*(TEXT("mode.") + Mode)) + TEXT(" ") + ToolKey(Idx); }
			else { Lit = TEXT("tool:") + ToolId; Key = ToolKey(Idx); }
			Do = Tgt;
		}
		else if (Tgt.StartsWith(TEXT("panel:")) && Now_ == EGuideNow::Rest)
		{
			Lit = Tgt; Do = Tgt;
			Key = KeyText(Tgt == TEXT("panel:lines") ? TEXT("win.lines") : TEXT("win.trains"));
			// Buying follows the mode in hand: the guide takes the step's mode first.
			if (Tgt == TEXT("panel:vehicles") && BuildMode != S->Mode) { Lit = FString(TEXT("mode:")) + S->Mode; Key = KeyText(*(FString(TEXT("mode.")) + S->Mode)) + TEXT(" ") + Key; }
		}
		else if (Now_ == EGuideNow::Window || Now_ == EGuideNow::WindowEngine)
		{
			// The first row the depot offers (an engine first; once it has one the roster turns to what it pulls).
			// An engine while the train has none; then a coach that seats people (not the mail van the list may show first).
			const bool bWantEngine = Now_ == EGuideNow::Window;
			for (const TPair<FString, FWbRect>& Mk : Marks)
			{
				if (!Mk.Key.StartsWith(TEXT("stock:"))) { continue; }
				const FString StockId = Mk.Key.Mid(6);
				const FWbVmStock* St = Model.Stock.FindByPredicate([&](const FWbVmStock& X) { return X.Id == StockId; });
				if (St && (bWantEngine ? St->bCanLead : St->Role == TEXT("coach"))) { Lit = Mk.Key; break; }
				if (Lit.IsEmpty()) { Lit = Mk.Key; }      // nothing better on the page: the first row
			}
		}
		else if (Now_ == EGuideNow::WindowReady) { Lit = TEXT("buy"); }
		Kicker = Chapter == TEXT("first") ? WB_GUIDE_T(TEXT("Your first line · {n} of {of}")).Replace(TEXT("{n}"), *FString::FromInt(Nth)).Replace(TEXT("{of}"), *FString::FromInt(Of)) : WB_GUIDE_T(TEXT("Goal")) + TEXT(" · ") + WB_GUIDE_T(*Chapter);
		if (FCString::Strcmp(S->Id, TEXT("earn")) == 0) { Key = KeyText(TEXT("view.follow")); }
		// The places in the world.
		auto AddTown = [&](const FString& Id, const FString& Label)
		{
			if (const FWbWorldThing* T = TownThing(Id)) { G.Markers.Add({ T->Anchor, T->MapPos, Label, T->Id, TownName(Id) }); }
		};
		auto AddThing = [&](uint8 Type, const FString& Key2, const FString& Label)
		{
			for (const FWbWorldThing& T : Things) { if (T.Type == Type && T.OpenKey == Key2) { G.Markers.Add({ T.Anchor, T.MapPos, Label, T.Id, T.Text }); return; } }
		};
		switch (S->World)
		{
		case EGuideWorld::Towns:
			if (FCString::Strcmp(S->Id, TEXT("track")) == 0) { AddTown(G.TownA, WB_GUIDE_T(TEXT("From here"))); AddTown(G.TownB, WB_GUIDE_T(TEXT("To here"))); G.bPath = true; }
			else { AddTown(G.TownA, NameA); AddTown(G.TownB, NameB); }
			break;
		case EGuideWorld::TownA: AddTown(G.TownA, FCString::Strncmp(S->Id, TEXT("bus"), 3) == 0 ? WB_GUIDE_T(TEXT("Bus stops here")) : WB_GUIDE_T(TEXT("Station here"))); break;
		case EGuideWorld::TownB: AddTown(G.TownB, WB_GUIDE_T(TEXT("Station here"))); break;
		case EGuideWorld::StationA: if (!C.StationA.IsEmpty()) { AddThing(1, C.StationA, WB_GUIDE_T(TEXT("Depot near here"))); } break;
		case EGuideWorld::Stations:
			if (Editing)
			{
				if (!C.StationA.IsEmpty() && !Editing->StopIds.Contains(C.StationA)) { AddThing(1, C.StationA, WB_GUIDE_T(TEXT("Click"))); }
				else if (!C.StationB.IsEmpty() && !Editing->StopIds.Contains(C.StationB)) { AddThing(1, C.StationB, WB_GUIDE_T(TEXT("Click"))); }
			}
			break;
		case EGuideWorld::Train:
			for (const FWbWorldThing& T : Things) { if (T.Type == 2) { if (const FWbVmLine* L = Model.Line(T.LineId); L && L->Mode == TEXT("rail")) { G.Markers.Add({ T.Anchor, T.MapPos, WB_GUIDE_T(TEXT("Your train")), T.Id }); break; } } }
			break;
		case EGuideWorld::Industry:
		{
			// A primary industry near the first station (or the view), named in the sentence.
			if (G.IndustryId.IsEmpty() || !Model.Industry(G.IndustryId))
			{
				FVector2f From = Mini.SizeM * 0.5f;
				for (const FWbWorldThing& T : Things) { if (T.Type == 1 && T.OpenKey == C.StationA) { From = T.MapPos; } }
				float Best = TNumericLimits<float>::Max();
				for (const FWbVmIndustry& I : Model.Industries) { if (I.Kind == 0) { const float Dd = FVector2f::DistSquared(I.MapPos, From); if (Dd < Best) { Best = Dd; G.IndustryId = I.Id; } } }
			}
			if (const FWbVmIndustry* I = Model.Industry(G.IndustryId))
			{
				Text = Text.Replace(TEXT("{I}"), *I->Name);
				AddThing(5, I->Id, I->TypeName.IsEmpty() ? I->Name : I->TypeName);
			}
			break;
		}
		default: break;
		}
		if (FCString::Strcmp(S->Id, TEXT("air.ports")) == 0 && C.Airports == 1) { G.Markers.Reset(); }
	}

	// ---- an answer to what the player is asking now: shown instead, once, while its tool is in hand ----
	FString TipId;
	{
		const FString StepTool = S && FString(S->Target).StartsWith(TEXT("tool:")) ? FString(S->Target).Mid(5) : FString();
		for (const FGuideTip& T : GuideTips())
		{
			if (G.Seen.Contains(T.Id)) { continue; }
			const bool bAirBuy = FCString::Strcmp(T.Tool, TEXT("@airport")) == 0 && C.Airports >= 1 && !C.bAirRuns && BuildMode == TEXT("air") && Tool.IsEmpty();
			if ((Tool == T.Tool && Tool != StepTool) || bAirBuy) { TipId = T.Id; Text = WB_GUIDE_T(T.Text); Kicker = WB_GUIDE_T(TEXT("Tip")); Key.Reset(); Lit.Reset(); Do.Reset(); if (bAirBuy) { Do = TEXT("panel:vehicles"); Key = KeyText(TEXT("win.trains")); Lit = TEXT("panel:vehicles"); } break; }
		}
	}
	// ---- a train that cannot get through: said where the player looks, with the way to the gap ----
	if (Tool.IsEmpty() && LineEdit.IsEmpty())
	{
		for (const FWbVmVehicle& V : Model.Vehicles)
		{
			if (V.State != TEXT("lost")) { continue; }
			TipId.Reset();
			Kicker = WB_GUIDE_T(TEXT("Your train is stuck"));
			Text = (V.StateText.IsEmpty() ? WB_GUIDE_T(TEXT("It cannot get through: the track does not connect.")) : WbT(V.StateText) + TEXT(".")) + TEXT(" ") + WB_GUIDE_T(TEXT("Lay track across the gap and it sets off by itself."));
			Key.Reset(); Lit.Reset(); Do = TEXT("gap:") + V.Id;
			G.Markers.Reset();
			for (const FWbWorldThing& T : Things) { if (T.Type == 2 && T.OpenKey == V.Id) { G.Markers.Add({ T.Anchor, T.MapPos, WB_GUIDE_T(TEXT("Stuck")), T.Id, T.Text }); } }
			break;
		}
	}
	G.Tip = TipId;
	if (Text.IsEmpty() && Now - G.DoneAt > 2.2) { return; }

	// The braces: names and keys, after translation.
	// The turn key: "opt.rotate" while it exists (main), "build.shape" once interface's night-4 keys land (T turns).
	auto KeyOr = [&](const TCHAR* A, const TCHAR* B) { const FString K = KeyText(A); return K == TEXT("None") || K.IsEmpty() ? KeyText(B) : K; };
	auto Fill = [&](const FString& In) { return In.Replace(TEXT("{A}"), *NameA).Replace(TEXT("{B}"), *NameB)
		.Replace(TEXT("{turn}"), *KeyOr(TEXT("opt.rotate"), TEXT("build.shape")))
		.Replace(TEXT("{option}"), *KeyOr(TEXT("build.option"), TEXT("opt.rotate")))
		.Replace(TEXT("{follow}"), *KeyOr(TEXT("view.follow"), TEXT("cam.focus")))
		.Replace(TEXT("{buy}"), *KeyText(TEXT("win.trains"))); };
	Text = Fill(Text);

	// ---- the card: above the bar (and above the strip of the tool in hand or the line being drawn) ----
	const bool bDoneShow = Now - G.DoneAt < 1.6;
	const bool bBusy = ToolCount > 0 || bDemand || ToolLine.bDragging;     // the strip and the profile speak while dragging
	const uint32 AnimId = MakeId(TEXT("guide.anim"));
	const float Show = Anim(AnimId, (!Text.IsEmpty() || bDoneShow) && !bBusy ? 1.0f : 0.0f, Theme.Ms(TEXT("t-open"), 140.0f));
	if (Show <= 0.01f) { return; }
	const bool bStrip = !Tool.IsEmpty() || !LineEdit.IsEmpty();
	// One place, whether a tool is in hand or not: a card that jumps when its own click takes the tool lands its old
	// spot under the pointer on the strip, whose tooltip then covers it.
	// Night 5: the guide's card stands on top of the bottom stack (the strip, two rows high, and the profile), never on it.
	float Base = BarTop - 8.0f - 66.0f - 6.0f;
	if (bStrip) { Base = FMath::Min(Base, StackTop - 6.0f); }
	if (Snack.bOn) { Base = FMath::Min(Base, SnackTop - 8.0f); }      // above a snack ("Road depot built ..."), never under it
	(void)bStrip;
	const FWbFont FK = FWbFont::Tight(10.0f, 0.04f), FT = FWbFont::W(500, 14.0f), FB = FWbFont::W(500, 12.0f);

	if (G.bHidden && TipId.IsEmpty())
	{
		// Put away: a small chip that brings it back.
		const FString Lbl = WB_GUIDE_T(TEXT("Guide"));
		const float Wd = FMath::CeilToFloat(10.0f + 16.0f + 6.0f + D.TextW(Lbl, FB) + 10.0f);
		const FWbRect R(FMath::RoundToFloat((W - Wd) * 0.5f), Base - 26.0f, Wd, 26.0f);
		const uint32 Id = MakeId(TEXT("guide.chip"));
		GuideRect = R;
		BeginSurface(Id, R);
		bool bHover = false;
		const bool bClicked = Click(Id, R, &bHover);
		Pane(R);
		if (bHover) { D.Fill(R.Inset(1.0f), P->Hover, 6.0f); Tip(R, FWbTip{ WB_GUIDE_T(TEXT("Show the guide")), FString(), WB_GUIDE_T(TEXT("The next step of your first game, and goals to try.")) }); }
		Mark(TEXT("guide.chip"), R);
		Ico(IconOr(TEXT("hint"), TEXT("why")), R.X + 10.0f, R.Y + 5.0f, 16.0f, P->AccentText);
		D.TextBox(R.X + 32.0f, R.Y + 3.0f, 20.0f, Lbl, FB, P->Text2);
		EndSurface();
		if (bClicked) { G.bHidden = false; G.Save(); }
		G.Markers.Reset();
		return;
	}

	const FString ShownText = bDoneShow && !G.DoneText.IsEmpty() ? Fill(G.DoneText) : Text;
	const FString ShownKicker = bDoneShow ? WB_GUIDE_T(TEXT("Done")) : Kicker;
	const FString SkipLbl = TipId.IsEmpty() ? WB_GUIDE_T(TEXT("Skip")) : WB_GUIDE_T(TEXT("Got it"));
	const bool bGap = Do.StartsWith(TEXT("gap:"));
	const bool bShowMe = !bDoneShow && ((G.Markers.Num() > 0 && OnGoTo) || bGap);
	const FString ShowLbl = bGap ? WB_GUIDE_T(TEXT("Show the gap")) : WB_GUIDE_T(TEXT("Show me"));
	const float KeyW = Key.IsEmpty() || bDoneShow ? 0.0f : KeyChipWidth(Key) + 10.0f;
	const float SkipW = D.TextW(SkipLbl, FB) + 16.0f, ShowW = bShowMe ? D.TextW(ShowLbl, FB) + 16.0f + 4.0f : 0.0f;
	const float TextW = FMath::Max(D.TextW(ShownText, FT), D.TextW(ShownKicker, FK));
	const float Wd = FMath::CeilToFloat(FMath::Min(12.0f + 20.0f + 10.0f + TextW + 12.0f + KeyW + ShowW + SkipW + 4.0f + 24.0f + 6.0f, W - 80.0f));
	const float Ht = 50.0f;   // a little larger than the bars: it is the one thing a newcomer must read
	const FWbRect R(FMath::RoundToFloat((W - Wd) * 0.5f), Base - Ht, Wd, Ht);
	if (Show < 1.0f) { D.PushXf(FVector2f(0.0f, 4.0f * (1.0f - Show)), 1.0f, FVector2f::ZeroVector, Show); }
	const uint32 Id = MakeId(TEXT("guide"));
	GuideRect = R;
	BeginSurface(Id, R);
	bool bHover = false, bHeld = false;
	const FWbRect CloseR(R.R() - 6.0f - 24.0f, R.Y + 13.0f, 24.0f, 24.0f);
	const FWbRect SkipR(CloseR.X - 4.0f - SkipW, R.Y + 13.0f, SkipW, 24.0f);
	const FWbRect ShowR(SkipR.X - ShowW, R.Y + 13.0f, ShowW - 4.0f, 24.0f);
	const bool bOnButtons = CloseR.Contains(In.Mouse) || SkipR.Contains(In.Mouse) || (bShowMe && ShowR.Contains(In.Mouse));
	// The card's own click only off its buttons: a press it took would never reach Show me, Skip or close.
	const bool bClicked = !bOnButtons && Click(Id, R, &bHover, &bHeld);
	Pane(R);
	// The accent rule on the left edge: this is the guide speaking.
	D.FillR(FWbRect(R.X + 1.0f, R.Y + 6.0f, 2.0f, Ht - 12.0f), bDoneShow ? P->Pos : P->Accent, FVector4f(0, 1, 1, 0));
	if (bHover && !bOnButtons && !Do.IsEmpty()) { D.Fill(R.Inset(1.0f), P->Hover, 6.0f); }
	Mark(TEXT("guide"), R);
	float X = R.X + 12.0f;
	Ico(bDoneShow ? FString(TEXT("check")) : IconOr(TEXT("hint"), TEXT("why")), X, R.Y + 15.0f, 20.0f, bDoneShow ? P->Pos : P->AccentText);
	X += 30.0f;
	D.TextBox(X, R.Y + 6.0f, 14.0f, ShownKicker, FK, bDoneShow ? P->Pos : P->AccentText);
	const float Tw = FMath::Min(D.TextW(ShownText, FT), Wd - (X - R.X) - KeyW - ShowW - SkipW - 40.0f);
	D.PushClip(FWbRect(X, R.Y + 19.0f, Tw + 2.0f, 28.0f));
	D.TextBox(X, R.Y + 21.0f, 22.0f, ShownText, FT, P->Text);
	D.PopClip();
	X += Tw + 12.0f;
	if (KeyW > 0.0f) { KeyChip(X, R.Y + 24.0f, Key); }
	bool bShowClicked = false, bSkipClicked = false, bCloseClicked = false;
	if (!bDoneShow)
	{
		if (bShowMe)
		{
			const FWbTip Ts{ ShowLbl, FString(), WB_GUIDE_T(TEXT("Takes the camera to the place this step is about.")) };
			bShowClicked = Btn(MakeId(TEXT("guide.show")), ShowR, ShowLbl, nullptr, EWbBtn::Ghost, &Ts, nullptr, 0);
			Mark(TEXT("guide.show"), ShowR);
		}
		const FWbTip Tk{ SkipLbl, FString(), TipId.IsEmpty() ? WB_GUIDE_T(TEXT("Leaves this step out and goes on to the next.")) : WB_GUIDE_T(TEXT("Puts this tip away for good.")) };
		bSkipClicked = Btn(MakeId(TEXT("guide.skip")), SkipR, SkipLbl, nullptr, EWbBtn::Ghost, &Tk, nullptr, 0);
		Mark(TEXT("guide.skip"), SkipR);
		const FWbTip Tc{ WB_GUIDE_T(TEXT("Hide the guide")), FString(), WB_GUIDE_T(TEXT("Hide it for now, or turn it off for good.")) };
		bCloseClicked = IconBtn(MakeId(TEXT("guide.close")), CloseR, TEXT("close"), false, &Tc);
		Mark(TEXT("guide.close"), CloseR);
	}
	EndSurface();
	if (Show < 1.0f) { D.PopXf(); }

	// ---- the control the step needs, lit: an accent ring that breathes ----
	if (!Lit.IsEmpty() && !bDoneShow)
	{
		if (const FWbRect* M = Marks.Find(Lit))
		{
			const FWbRect LitR = *M;
			Mark(TEXT("guide.lit"), LitR);      // scripts follow what the guide lights
			const float Pulse = 0.5f + 0.5f * FMath::Sin(float(Now) * 4.0f);
			const FWbRect Ring = M->Inset(-3.0f - 1.5f * Pulse);
			D.Stroke(Ring.Inset(-1.0f), P->EdgeLo.MulA(0.6f), 7.0f, 1.0f, false);
			D.Stroke(Ring, P->Accent.MulA(0.6f + 0.4f * Pulse), 6.0f, 2.0f, false);
		}
	}

	// ---- what the card's buttons do ----
	if (bShowClicked && bGap) { GuideShowGap<EWbAct>(*this, Do.Mid(4)); }
	else if (bShowClicked && G.Markers.Num() > 0)
	{
		// The place the player cannot see yet (the second town while the first is in view); else the first.
		FVector2f Go = G.Markers[0].MapPos;
		for (const FWbGuide::FMarker& M : G.Markers)
		{
			FVector2f At;
			const bool bFront = Project && Project(M.Anchor, At);
			if (!bFront || At.X < 0.0f || At.X > W || At.Y < TopH || At.Y > DockTop) { Go = M.MapPos; break; }
		}
		OnGoTo(Go);
	}
	if (bSkipClicked)
	{
		if (!TipId.IsEmpty()) { G.Seen.Add(TipId); }
		else if (S) { G.Skipped.Add(S->Id); }
		G.Save();
	}
	if (bCloseClicked)
	{
		OpenMenu({ FString(TEXT("eye|")) + WB_GUIDE_T(TEXT("Hide for now")) + TEXT("|"), FString(TEXT("close|")) + WB_GUIDE_T(TEXT("Turn the guide off")) + TEXT("|") }, CloseR, TEXT("guide"));
	}
	const FString Pick = TakeMenuPick(TEXT("guide"));
	if (Pick == WB_GUIDE_T(TEXT("Hide for now"))) { G.bHidden = true; G.Save(); }
	else if (Pick == WB_GUIDE_T(TEXT("Turn the guide off")))
	{
		SetGuideOn(false);
		ShowSnack(TEXT("hint"), 0, WB_GUIDE_T(TEXT("The guide is off")), FString(), FString(), FString(), 5.0f);
	}
	if (bClicked && !Do.IsEmpty())
	{
		if (Do.StartsWith(TEXT("tool:"))) { SetTool(Do.Mid(5)); }
		else if (bGap) { GuideShowGap<EWbAct>(*this, Do.Mid(4)); }
		else if (Do.StartsWith(TEXT("panel:")))
		{
			if (S && Do == TEXT("panel:vehicles") && BuildMode != S->Mode && TipId.IsEmpty()) { SetBuildMode(S->Mode); }
			OpenPanel(Do.Mid(6));
		}
	}
}
