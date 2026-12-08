// Step 2a (the notes of step 2a-first-chain section 3): the context panel on the right edge, drawn to the light mock-up
// (art/2d/ui2/look_light/ui2_light.png). One card for the thing clicked: a train (its vehicles as side pictures, its
// name, a route line with its stations as dots and its own place on it, facts as icon and number, what it carries as
// goods chips, the orders as rows with the station's picture and flags, round icon buttons), a depot (the trains
// inside as picture strips, the buy tray as picture tiles with their cost in goods chips), a station (what waits
// there, what it reaches, the trains that call), or the train list (picture strips with a state icon; the reason on
// hover only). Plus the name signs over stations (with their goods chips) and the mark over the selected train.
// Every control is an action id (UWbGame::Action), so scripts press it by name; the ids of 1b are kept
// (the notes of step 2a, ui-panels, lists what changed).
#include "Ui/WbPanels.h"
#include "Algo/Reverse.h"
#include "Ui/WbSaveUi.h"
#include "Ui/WbUiLang.h"
#include "WbCamera.h"
#include "WbChain.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTools.h"
#include "WbTrains.h"
#include "WbTune.h"

namespace
{
	const float DockW = 336.0f, Pad = 14.0f;
	const FWbShadowLayer CardShadow{ 0.0f, 2.0f, 9.0f, FWbCol(0.16f, 0.11f, 0.05f, 0.22f) };
}

/** A station's sign's name (ticket: the condensed face in capitals, as the painting's "LINDACH EAST"). */
static FWbFont WbSignFont() { return GWbTicket ? FWbFont::Tight(14.0f, 0.0f, 600).Caps(0.05f) : FWbFont::W(600, 13.0f); }

// ------------------------------------------------------------------------------------------------ the pictures' names

namespace WbPic
{
	// the chain's vehicle table (2b: every kind's picture is "veh_<the core's key>"), set where a panel is made
	static const FWbChain* GChain = nullptr;
	FName Vehicle(wbg::VehicleKind K)
	{
		if (GChain) { if (const FWbVehicleInfo* V = GChain->Vehicle(uint8(K))) { if (!V->Picture.IsNone()) { return V->Picture; } } }
		switch (K)
		{
		case wbg::VehicleKind::TankEngine: return TEXT("veh_tank_engine");
		case wbg::VehicleKind::TenderEngine: return TEXT("veh_tender_engine");
		case wbg::VehicleKind::Coach: return TEXT("veh_coach");
		case wbg::VehicleKind::CoveredVan: return TEXT("veh_covered_van");
		case wbg::VehicleKind::LogWagon: return TEXT("veh_log_wagon");
		default: return TEXT("veh_open_wagon");
		}
	}
	FName Station() { return TEXT("pic_station_small"); }
	FName Depot() { return TEXT("pic_depot"); }
}

namespace
{
	// Until the picture atlas is in: the icon set's nearest symbol for a picture name, so the layout can be judged.
	FName StandInIcon(FName Pic)
	{
		const FString S = Pic.ToString();
		if (S.Contains(TEXT("goods_engine"))) { return TEXT("steam"); }
		if (S.Contains(TEXT("engine"))) { return TEXT("steam_l"); }
		if (S.Contains(TEXT("coach"))) { return TEXT("coach"); }
		if (S.Contains(TEXT("van"))) { return TEXT("wagon"); }
		if (S.Contains(TEXT("wagon"))) { return TEXT("wagon_s"); }
		if (S.Contains(TEXT("passenger"))) { return TEXT("passengers"); }
		if (S.Contains(TEXT("hamlet"))) { return TEXT("home_s"); }
		if (S.Contains(TEXT("village"))) { return TEXT("home"); }
		if (S.Contains(TEXT("city"))) { return TEXT("town"); }
		if (S.Contains(TEXT("town_town")) || S == TEXT("pic_town")) { return TEXT("town_s"); }
		if (S.Contains(TEXT("site")) && !S.Contains(TEXT("site_"))) { return TEXT("building_site"); }
		if (S.Contains(TEXT("coal"))) { return TEXT("coal"); }
		if (S.Contains(TEXT("ore"))) { return TEXT("iron_ore"); }
		if (S.Contains(TEXT("ironworks"))) { return TEXT("steel_mill"); }
		if (S.Contains(TEXT("iron"))) { return TEXT("steel"); }
		if (S.Contains(TEXT("pit")) || S.Contains(TEXT("mine"))) { return TEXT("colliery"); }
		if (S.Contains(TEXT("logs"))) { return TEXT("wood"); }
		if (S.Contains(TEXT("timber"))) { return TEXT("planks"); }
		if (S.Contains(TEXT("brick"))) { return TEXT("industry"); }
		if (S.Contains(TEXT("camp"))) { return TEXT("forest"); }
		if (S.Contains(TEXT("sawmill"))) { return TEXT("sawmill"); }
		if (S.Contains(TEXT("station"))) { return TEXT("station"); }
		if (S.Contains(TEXT("depot"))) { return TEXT("depot"); }
		if (S.Contains(TEXT("signal"))) { return TEXT("signals"); }
		if (S.Contains(TEXT("tunnel"))) { return TEXT("tunnel"); }
		if (S.Contains(TEXT("bridge"))) { return TEXT("bridge"); }
		if (S.Contains(TEXT("trains"))) { return TEXT("steam"); }
		if (S.Contains(TEXT("towns"))) { return TEXT("town"); }
		if (S.Contains(TEXT("age"))) { return TEXT("era_clock"); }
		return TEXT("info");
	}
	// Width over height: the atlas's own; for a name it does not have yet, the stand-in's proportions.
	float Aspect(FName Pic)
	{
		if (FWbUiPictures::Get().Has(Pic)) { return FWbDraw::PictureAspect(Pic); }
		const FString S = Pic.ToString();
		if (S.StartsWith(TEXT("side_"))) { return 256.0f / 144.0f; }
		return 1.0f;
	}
}

// ------------------------------------------------------------------------------------------------ the parts

FWbPanels::FWbPanels(FWbHud& InHud) : H(InHud), D(InHud.D), Game(InHud.Game) { WbPic::GChain = Game ? &Game->Chain() : nullptr; }

void FWbPanels::Card(const FWbRect& R)
{
	D.Card(R);
	H.Panes.Add(R);
}

float FWbPanels::PicW(FName Name, float Ht) const { return Ht * Aspect(Name); }

FWbRect FWbPanels::Pic(FName Name, const FWbRect& R, float Alpha, bool bAlignLeft, bool bDim, bool bMirror)
{
	const float A = Aspect(Name);
	float Pw = R.W, Ph = R.W / A;
	if (Ph > R.H) { Ph = R.H; Pw = R.H * A; }
	const FWbRect P(bAlignLeft ? R.X : R.X + (R.W - Pw) * 0.5f, R.Y + (R.H - Ph) * 0.5f, Pw, Ph);
	if (FWbUiPictures::Get().Has(Name)) { D.Picture(Name, P, FWbCol(1, 1, 1, Alpha), bDim, bMirror); return P; }
	// a name the atlas does not have (yet): the icon set's nearest symbol, so the layout still reads
	const float S = FMath::Min(P.W, P.H) * 0.95f;
	D.Icon(StandInIcon(Name), P.X + (P.W - S) * 0.5f, P.Y + (P.H - S) * 0.5f, S, D.L.Ink.MulA(Alpha * (bDim ? 0.4f : 1.0f)));
	return P;
}

float FWbPanels::ChipW(FName Picture, const FString& Num, float Ht) const
{
	return D.ChipsW(Ht, { FWbChipPart(Picture, Num.IsEmpty() ? FString(TEXT(" ")) : Num) }, EWbChip::Flat);
}

float FWbPanels::Chip(float X, float Y, float Ht, FName Picture, const FString& Num, bool bShort, bool bLock)
{
	// a part with no text is ui-shell's dimmed chip with a padlock
	return D.Chips(X, Y, Ht, { FWbChipPart(Picture, bLock ? FString() : Num.IsEmpty() ? FString(TEXT(" ")) : Num, bShort) }, EWbChip::Flat);
}

void FWbPanels::BoldIcon(FName Icon, float X, float Y, float Size, const FWbCol& C)
{
	// the icon set's thin line drawn a device pixel heavier (four passes a device pixel apart), so a symbol on the
	// ivory reads at the weight of the mock-up's; the art is the set's own
	const float O = 1.0f / FMath::Max(0.5f, D.GetScale());
	D.Icon(Icon, X, Y, Size, C);
	D.Icon(Icon, X + O, Y, Size, C);
	D.Icon(Icon, X, Y + O, Size, C);
	D.Icon(Icon, X + O, Y + O, Size, C);
}

void FWbPanels::Fact(const FWbRect& R, FName Icon, const FString& Num, const FString& Tip)
{
	D.Label(R);     // ticket: a luggage label
	const FWbFont Ft = D.L.Number(GWbTicket ? 20.0f : 17.0f);     // round 2: tall narrow figures in the framed box
	const float Is = 22.0f, Tw = D.TextW(Num, Ft), X = R.X + (R.W - Is - 8.0f - Tw) * 0.5f;
	BoldIcon(Icon, X, R.Y + (R.H - Is) * 0.5f, Is, D.L.Ink);
	D.TextBox(X + Is + 8.0f, R.Y, R.H, Num, Ft, D.L.Ink);
	Hint(R, FName(*(TEXT("fact_") + Icon.ToString())), Tip);
}

EWbLook FWbPanels::Hit(FName Id, const FWbRect& R, bool bOn, bool bEnabled)
{
	// a greyed control (off_*) is drawn and not registered, as in 1b
	if (!bEnabled) { return EWbLook::Locked; }
	return H.Hit(Id, R, bOn, false);
}

void FWbPanels::Tip(FName Id, const FWbRect& R, const FString& Name, const FString& Key)
{
	H.Tip(Id, R, Name, Key);
}

bool FWbPanels::Round(FName Id, float Cx, float Cy, float Rad, FName Icon, bool bOn, bool bEnabled, const FString& TipName, const FString& Key, const FWbCol* InkIn)
{
	const FWbRect R(Cx - Rad, Cy - Rad, Rad * 2.0f, Rad * 2.0f);
	const EWbLook S = Hit(Id, R, bOn, bEnabled);
	const FWbCol None(0, 0, 0, 0);
	CtlBegin(R);
	D.RoundButton(R, Icon, S, &None);     // the button; its symbol drawn here, bold
	const FWbCol Ink = InkIn ? *InkIn : !bEnabled ? D.L.Ink3.MulA(0.7f) : bOn ? D.L.Accent : D.L.Ink;
	if (Icon == FName(TEXT("stop_square")))
	{
		// stop: a solid square in the warning red (the mock-up's), a plain shape of the interface
		const float Q = FMath::RoundToFloat(Rad * 0.62f);
		D.Fill(FWbRect(Cx - Q * 0.5f, Cy - Q * 0.5f, Q, Q), Ink, 2.0f);
	}
	else
	{
		const float Is = FMath::RoundToFloat(Rad * 1.05f);
		BoldIcon(Icon, Cx - Is * 0.5f, Cy - Is * 0.5f, Is, Ink);
	}
	CtlEnd();
	if (bEnabled && !bOn && H.GuideGlows.Contains(Id)) { H.GuideCue(R, Rad, 2); }     // n5-first: the guide points here
	if (bEnabled) { Tip(Id, R, TipName, Key); }
	return S == EWbLook::Hover || S == EWbLook::Pressed;
}

bool FWbPanels::Tile(FName Id, const FWbRect& R, FName Picture, bool bOn, bool bLocked, const FString& TipName, const TArray<FWbChipPart>& Cost, FName LockPicture)
{
	// a locked tile is ui-shell's locked control: pale with a padlock, its click opens the research tree, its hover
	// shows the node that opens it
	const EWbLook S = H.Hit(Id, R, bOn, bLocked);
	D.Tile(R, Picture, S, Cost, 0.0f, StandInIcon(Picture));
	if (!bLocked && !bOn && H.GuideGlows.Contains(Id)) { H.GuideCue(R, -1.0f, 3, false); }     // n5-first: the wagon to buy
	H.Tip(Id, R, TipName, FString(), bLocked ? LockPicture : NAME_None);
	return R.Contains(H.MouseRef);     // hovered, locked or not
}

void FWbPanels::Progress(const FWbRect& R, float T)
{
	D.Progress(R, T);
}

bool FWbPanels::Row(FName Id, const FWbRect& R, bool bSel, const FString& TipName)
{
	const EWbLook S = H.Hit(Id, R, bSel, false);
	const float Rw = GWbTicket ? 0.0f : D.L.RadiusWell;     // ticket: rows are square, as a timetable's
	if (bSel) { D.Fill(R, D.L.AccentWash, Rw); }
	else if (S == EWbLook::Hover || S == EWbLook::Pressed) { D.Fill(R, S == EWbLook::Pressed ? RowPress() : RowHover(), Rw); }
	H.Tip(Id, R, TipName, FString());
	return S == EWbLook::Hover || S == EWbLook::Pressed;
}

bool FWbPanels::Hint(const FWbRect& R, FName Key, const FString& TipName)
{
	H.Tip(Key, R, TipName, FString());
	return R.Contains(H.MouseRef);
}

TArray<FName> FWbPanels::SidePics(const wbg::TrainInfo& T) const
{
	// the side pictures, head first; a wagon with goods aboard shows its loaded picture where the atlas has one
	TArray<FName> Out;
	const FWbTrainCargo Cg = Game->Chain().TrainCargo(T.id);
	if (Cg.Vehicles.Num() == int32(T.vehicles.size()))
	{
		for (const FWbVehicleLoad& V : Cg.Vehicles)
		{
			FString Base = V.Picture.ToString();
			if (Base.StartsWith(TEXT("veh_"))) { Base = TEXT("side_") + Base; }
			const FName Loaded(*(Base + TEXT("_loaded")));
			Out.Add(V.Amount > 0 && FWbUiPictures::Get().Has(Loaded) ? Loaded : FName(*Base));
		}
		return Out;
	}
	for (wbg::VehicleKind K : T.vehicles) { Out.Add(FName(*(TEXT("side_") + WbPic::Vehicle(K).ToString()))); }
	return Out;
}

float FWbPanels::StripW(const TArray<FName>& V, float Ht) const
{
	float Want = 0.0f;
	for (FName P : V) { Want += PicW(P, Ht); }
	return Want;
}

float FWbPanels::Strip(float X, float Y, float Ht, const TArray<FName>& V0, float MaxW, float Alpha, bool bMirror, TArray<FWbRect>* OutRects)
{
	if (OutRects) { OutRects->Reset(); OutRects->SetNum(V0.Num()); }
	// running right: the train drawn the other way round, engine on the right, every picture mirrored
	TArray<FName> V = V0;
	if (bMirror) { Algo::Reverse(V); }
	// the side pictures edge to edge at one height (one scale); a long train shrinks to fit, down to two thirds,
	// then the rest is "+n"
	const float Want = StripW(V, Ht);
	const float S = Want > MaxW ? FMath::Max(0.5f, MaxW / Want) : 1.0f;
	const float Hs = Ht * S;
	float Px = X;
	for (int32 i = 0; i < V.Num(); ++i)
	{
		const float Pw = PicW(V[i], Hs);
		if (Px + Pw > X + MaxW - (i + 1 < V.Num() ? 22.0f : 0.0f) && i > 0)
		{
			D.TextBox(Px + 3.0f, Y, Ht, FString::Printf(TEXT("+%d"), V.Num() - i), D.L.Number(12.0f), D.L.Ink.MulA(Alpha));
			return Px + 24.0f - X;
		}
		Pic(V[i], FWbRect(Px, Y + (Ht - Hs), Pw, Hs), Alpha, false, false, bMirror);
		if (OutRects) { (*OutRects)[bMirror ? V.Num() - 1 - i : i] = FWbRect(Px, Y + (Ht - Hs), Pw, Hs); }
		Px += Pw;
	}
	return Px - X;
}

bool FWbPanels::WrongWagons(const wbg::TrainInfo& T, const TArray<FWbRect>& Rects, bool bGhost, bool bShownOnly)
{
	const FWbChain& Ch = Game->Chain();
	const FWbTrainTrouble* Tr = Ch.Troubles().Find(T.id);
	TSet<int32> Keep;
	const FWbVehicleInfo* Right = nullptr;
	if (Tr && Tr->Kind == EWbTrouble::NothingToCarry && Tr->CureWagon != 0xFF && (!bShownOnly || Tr->bShown))
	{
		Keep.Add(Tr->Good);
		for (const FWbVehicleInfo& V : Ch.Vehicles()) { if (V.Kind == Tr->CureWagon) { Right = &V; } }
	}
	else if (!Tr && !bShownOnly)
	{
		// s3b-game-c (the blind tester: the coach stayed on the log train for good, without a sign, once the log wagon was
		// added): a wagon that carries nothing its stations give is crossed out too, out of trouble
		for (const wbg::Order& O : Game->Core().orders(T.id))
		{
			if (O.kind != wbg::OrderKind::Station) { continue; }
			for (const FWbSite& S : Ch.Sites()) { if (S.Kind == EWbSiteKind::Station && S.Id == O.target) { Keep.Append(S.GivesGoods); } }
		}
		if (Keep.Num() == 0) { return false; }
	}
	else { return false; }
	float EndX = -1.0f, EndY = 0.0f, EndH = 0.0f;
	for (int32 k = 0; k < int32(T.vehicles.size()) && k < Rects.Num(); ++k)
	{
		const FWbRect& R = Rects[k];
		if (R.W <= 0.0f) { continue; }
		if (R.R() > EndX) { EndX = R.R(); EndY = R.Y; EndH = R.H; }
		const FWbVehicleInfo* V = nullptr;
		for (const FWbVehicleInfo& X : Ch.Vehicles()) { if (X.Kind == uint8(T.vehicles[k])) { V = &X; } }
		if (!V || V->bEngine || V->Good < 0 || Keep.Contains(V->Good)) { continue; }
		// the wrong wagon: a red cross over its picture (marked for selling)
		const FWbRect C = R.Inset(FMath::Min(R.W, R.H) * 0.12f);
		D.Lines({ FVector2f(C.X, C.Y), FVector2f(C.R(), C.B()) }, D.L.Neg, 2.5f);
		D.Lines({ FVector2f(C.X, C.B()), FVector2f(C.R(), C.Y) }, D.L.Neg, 2.5f);
	}
	if (bGhost && Right && EndX > 0.0f)
	{
		// the right wagon as a ghost after the train: its side picture faint, in a dashed teal outline
		const FName Side(*(TEXT("side_") + Right->Picture.ToString()));
		const float Pw = PicW(Side, EndH);
		const FWbRect G(EndX + 6.0f, EndY, Pw, EndH);
		Pic(Side, G, 0.45f);
		D.Stroke(G.Inset(-2.0f), D.L.Accent, 3.0f, 1.5f, false);
	}
	return true;
}

bool FWbPanels::TrainStall(uint32 Train, float Cx, float Cy, float Size, FName TipId)
{
	// round 3: a train standing with wagons that fit nothing here, or waiting its turn: the mark instead of the state
	const uint8 Stall = Game->Chain().TrainCargo(Train).Stall;
	if (Stall != 5 && Stall != 6) { return false; }
	return Mark(MarkFor(Stall), Cx, Cy, Size, (uint64(7) << 40) | (uint64(Train) << 8) | Stall, TipId);
}

FName FWbPanels::StateIcon(const wbg::TrainInfo& T, bool& bWarn) const
{
	wbg::Core& C = Game->Core();
	bWarn = false;
	if (C.train_wrecked(T.id)) { bWarn = true; return TEXT("broken"); }
	if (T.status == wbg::TrainStatus::NoWay || T.status == wbg::TrainStatus::NoWayDepot || T.lost) { bWarn = true; return TEXT("lost"); }
	const bool bWaits = !T.stopped && !C.wait_text(T.id).empty();
	if (T.depot) { return bWaits ? FName(TEXT("waiting")) : FName(TEXT("depot")); }
	if (T.stopped) { return TEXT("stop"); }
	const FWbTrainCargo Cg = Game->Chain().TrainCargo(T.id);
	if (Cg.State == EWbCargoState::WaitingFull) { return TEXT("waiting_hourglass"); }
	if (Cg.State != EWbCargoState::Moving || T.status == wbg::TrainStatus::Standing) { return TEXT("transfer"); }
	if (bWaits) { return TEXT("waiting"); }
	if (T.status == wbg::TrainStatus::HeadingDepot) { return TEXT("depot"); }
	return TEXT("running_v1");
}

// ------------------------------------------------------------------------------------------------ motion (ui-alive's calls)

void FWbPanels::ArriveBegin(const TCHAR* Name, int64 A, int64 B, const FWbRect& R, int32 How)
{
#if WB_UI_ALIVE
	D.BeginArrive(WbKey(Name, A, B), R, EWbArrive(How));
#endif
}

void FWbPanels::ArriveEnd()
{
#if WB_UI_ALIVE
	D.EndArrive();
#endif
}

void FWbPanels::CtlBegin(const FWbRect& R)
{
#if WB_UI_ALIVE
	D.BeginControl(R);
#endif
}

void FWbPanels::CtlEnd()
{
#if WB_UI_ALIVE
	D.EndControl();
#endif
}

float FWbPanels::Ease(const TCHAR* Name, int64 A, float Start, float Target, float HalfMs)
{
#if WB_UI_ALIVE
	return D.M.From(WbKey(Name, A), Start, Target, HalfMs);
#else
	return Target;
#endif
}

int64 FWbPanels::Roll(const TCHAR* Name, int64 A, int64 Value)
{
#if WB_UI_ALIVE
	return D.M.Roll(WbKey(Name, A), Value);
#else
	return Value;
#endif
}

void FWbPanels::Bar(const FWbRect& R, float T, const TCHAR* Name, int64 A, int64 B, float Alpha)
{
#if WB_UI_ALIVE
	D.Progress(R, T, Alpha, WbKey(Name, A, B));
#else
	D.Progress(R, T, Alpha);
#endif
}

// ------------------------------------------------------------------------------------------------ the panels

float FWbPanels::Header(const FWbRect& R, float Y)
{
	// the close button: a small round cross in the card's top right corner (Esc does the same)
	Round(FName(TEXT("dock_close")), R.R() - 17.0f, Y + 9.0f, 9.0f, TEXT("close"), false, true, TEXT("Close"), TEXT("Esc"));
	return Y;
}

void FWbPanels::Route(float X, float Y, float Wd, const wbg::TrainInfo& T, const std::vector<wbg::Order>& O)
{
	// The orders' stations as dots on a line, the train's own place between the one it left and the one it heads for.
	const int32 N = int32(O.size());
	// ticket: the stops' names in condensed capitals, as a timetable's line
	const FWbFont Fn = GWbTicket ? D.L.Label(11.0f) : F(600, 12.5f);     // round 2: small capitals, wide spacing (the painting's line)
	auto Name = [&](int32 i) { return O[i].kind == wbg::OrderKind::Depot ? FString(TEXT("Depot")) : Game->StationName(O[i].target); };
	auto PlaceOf = [&](int32 i, FVector& Out)
	{
		if (O[i].kind == wbg::OrderKind::Depot)
		{
			const wbg::DepotView Dv = Game->Core().depot_view(O[i].target);
			if (!Dv.id) { return false; }
			Out = Wb::ToUE(Dv.x + 0.5, Dv.y + 0.5, Dv.z);
			return true;
		}
		if (const FWbSite* S = Game->Chain().Site(EWbSiteKind::Station, O[i].target)) { Out = S->Anchor; return true; }
		return false;
	};
	// the line runs between the first and last names; with two stops the names sit beside the dots (as the mock-up)
	const float Ly = Y + 22.0f;
	TArray<float> Dx;
	float Lo = 0.0f, Hi = 0.0f;     // where the train's marker may stand (between the names, with two stops)
	// n5-sharp (play note 2026-11-23): a name too long for its room is shortened with an ellipsis
	auto Fit = [&](FString S, const FWbFont& Fo, float MaxW)
	{
		if (D.TextW(S, Fo) <= MaxW) { return S; }
		while (S.Len() > 1 && D.TextW(S.TrimEnd() + TEXT("\u2026"), Fo) > MaxW) { S.LeftChopInline(1); }
		return S.TrimEnd() + TEXT("\u2026");
	};
	if (N == 2)
	{
		// the two names share the line, each at most half of it less the room the train's marker needs
		const float Room = FMath::Max(40.0f, (Wd - 36.0f - 2.0f * 36.0f - 20.0f) * 0.5f);
		const FString N0 = Fit(Name(0), Fn, Room), N1 = Fit(Name(1), Fn, Room);
		const float W0 = D.TextW(N0, Fn), W1 = D.TextW(N1, Fn);
		Dx = { X + 4.0f, X + Wd - 4.0f };
		D.TextBox(X + 12.0f, Ly - 9.0f, 18.0f, N0, Fn, D.L.Ink);
		D.TextBox(X + Wd - 12.0f - W1, Ly - 9.0f, 18.0f, N1, Fn, D.L.Ink);
		D.Fill(FWbRect(X + 18.0f + W0, Ly - 0.5f, Wd - 36.0f - W0 - W1, GWbTicket ? 1.0f : 1.5f), GWbTicket ? D.L.Ink2 : D.L.Ink3, GWbTicket ? 0.0f : 0.5f);     // ticket: a printed rule
		Lo = X + 18.0f + W0 + 36.0f; Hi = X + Wd - 18.0f - W1 - 36.0f;
	}
	else
	{
		for (int32 i = 0; i < N; ++i) { Dx.Add(X + 4.0f + (Wd - 8.0f) * i / FMath::Max(1, N - 1)); }
		D.Fill(FWbRect(Dx[0], Ly - 0.5f, Dx.Last() - Dx[0], GWbTicket ? 1.0f : 1.5f), GWbTicket ? D.L.Ink2 : D.L.Ink3, GWbTicket ? 0.0f : 0.5f);
		Lo = Dx[0] + 17.0f; Hi = Dx.Last() - 17.0f;
		// n5-sharp (play note 2026-11-23, four names ran into each other): a dot for every stop, a name only where it
		// fits: the stop it heads for first, then the first and the last, then the others from the left; a name that
		// would run into one already placed is left out (the order list below names them all, and every dot names its
		// stop on hover). The first name starts at its dot, the last ends at its dot, the others are centred on theirs.
		const FWbFont Fs = GWbTicket ? D.L.Label(10.0f) : F(600, 11.0f);
		const int32 Cur = T.depot ? -1 : FMath::Clamp(T.current_order, 0, N - 1);
		TArray<int32> Pick;
		if (Cur >= 0) { Pick.Add(Cur); }
		Pick.AddUnique(0);
		Pick.AddUnique(N - 1);
		for (int32 i = 0; i < N; ++i) { Pick.AddUnique(i); }
		TArray<FVector2f> Taken;
		const float Gap = 10.0f;
		for (const int32 i : Pick)
		{
			const FString S = Fit(Name(i), Fs, FMath::Max(60.0f, Wd * 0.48f));
			const float Tw = D.TextW(S, Fs);
			const float A = i == 0 ? 0.0f : i == N - 1 ? 1.0f : 0.5f;
			const float X0 = FMath::Clamp(Dx[i] - Tw * A, X, X + Wd - Tw);
			bool bFree = true;
			for (const FVector2f& Tk : Taken) { if (X0 < Tk.Y + Gap && X0 + Tw > Tk.X - Gap) { bFree = false; break; } }
			if (!bFree) { continue; }
			Taken.Add(FVector2f(X0, X0 + Tw));
			D.TextBox(X0, Ly + 6.0f, 14.0f, S, Fs, i == Cur ? D.L.Ink : D.L.Ink2);
		}
	}
	for (int32 i = 0; i < N; ++i) { Hint(FWbRect(Dx[i] - 8.0f, Ly - 8.0f, 16.0f, 16.0f), FName(*FString::Printf(TEXT("route_stop_%d"), i)), Name(i)); }
	for (int32 i = 0; i < N; ++i)
	{
		const bool bCur = i == T.current_order;
		const float Rr = bCur ? 4.0f : 3.5f;
		D.Fill(FWbRect(Dx[i] - Rr, Ly - Rr, Rr * 2, Rr * 2), bCur ? D.L.Accent : D.L.Ink, Rr);
	}
	// where the train is: between the stop it left (the order before the current one) and the one it heads for
	if (T.depot || N < 2) { return; }
	const int32 To = FMath::Clamp(T.current_order, 0, N - 1), From = (To + N - 1) % N;
	FVector P, A, B;
	float Fr = 0.5f;
	if (Game->GetTrains() && Game->GetTrains()->EnginePos(T.id, P) && PlaceOf(From, A) && PlaceOf(To, B))
	{
		const double Da = FVector::Dist2D(P, A), Db = FVector::Dist2D(P, B);
		Fr = float(Da / FMath::Max(1.0, Da + Db));
	}
	const float Mx = FMath::Clamp(FMath::Lerp(Dx[From], Dx[To], Fr), Lo, FMath::Max(Lo, Hi));
	const bool bLeft = Dx[To] < Dx[From];
	const float Ew = 34.0f, Eh = 19.0f;
	Pic(T.vehicles.empty() ? FName(TEXT("side_veh_tank_engine")) : FName(*(TEXT("side_") + WbPic::Vehicle(T.vehicles[0]).ToString())), FWbRect(Mx - Ew * 0.5f, Ly - Eh - 2.0f, Ew, Eh), 1.0f, false, false, !bLeft);
	// a small arrow beside it, the way it runs (drawn as two strokes, part of the interface's lines)
	const float Ax = bLeft ? Mx - Ew * 0.5f - 9.0f : Mx + Ew * 0.5f + 9.0f, Ay = Ly - 2.0f - Eh * 0.5f, S = bLeft ? -1.0f : 1.0f;
	D.Lines({ FVector2f(Ax - 6.0f * S, Ay), FVector2f(Ax + 2.0f * S, Ay) }, D.L.Ink, 2.0f);
	D.Lines({ FVector2f(Ax - 2.0f * S, Ay - 4.0f), FVector2f(Ax + 2.0f * S, Ay), FVector2f(Ax - 2.0f * S, Ay + 4.0f) }, D.L.Ink, 2.0f);
}

void FWbPanels::Train(const FWbRect& R, float& Y)
{
	wbg::Core& C = Game->Core();
	const wbg::TrainInfo T = C.train(Game->PanelId);
	if (!T.id) { return; }
	const float X = R.X + Pad, Wd = R.W - 2 * Pad;
	// A live window on the train itself, above its strip; the close button sits on its corner. No control of a card may
	// move after the card has appeared (playtest 2b finding 3: the window came a quarter of a second late and pushed
	// every control down, so a click aimed at Stop landed on Add stop): whether the card has the window is decided by
	// the settings alone (live windows on: Motion on, not the Low preset, ui.live), never by whether the picture is
	// ready, where the train is or what it does. Until the picture is there, and for a train in its depot, the well
	// holds the engine's still picture.
	const float TopY = Y;
	{
		const bool bWindow = Game->Settings().bUiMotion && Game->Settings().Preset > 0 && FWbTune::Get().F(TEXT("ui.live"), 1.0f) >= 0.5f;
		if (bWindow)
		{
			const FName Still(*(TEXT("pic_") + WbPic::Vehicle(T.vehicles.empty() ? wbg::VehicleKind::TankEngine : T.vehicles[0]).ToString()));
			Y += 12.0f + Portrait(FWbRect(X, Y + 12.0f, Wd, 128.0f), Still, 3, T.id) - 6.0f;
		}
		Header(R, TopY + (bWindow ? 17.0f : 8.0f));
	}
	// the vehicles, side by side, head first
	Y += 12.0f;
	const float Sh = 40.0f;
	{
		const TArray<FName> Side = SidePics(T);
		const float Room = Wd - 22.0f, Sw = FMath::Min(StripW(Side, Sh), Room);
		// it runs right on the route line when it heads for a later stop than the one it left
		const std::vector<wbg::Order> Od = C.orders(T.id);
		const int32 No = int32(Od.size());
		const bool bRight = !T.depot && No >= 2 && FMath::Clamp(T.current_order, 0, No - 1) > (FMath::Clamp(T.current_order, 0, No - 1) + No - 1) % No;
		const float Gw = Game->Chain().Troubles().Contains(T.id) ? Sh * 1.6f : 0.0f;     // room for the right wagon's ghost
		TArray<FWbRect> Rects;
		Strip(X + (Room - FMath::Min(Sw + Gw, Room)) * 0.5f, Y, Sh, Side, Room - Gw, 1.0f, bRight, &Rects);
		WrongWagons(T, Rects, true, false);
	}
	Y += Sh + 12.0f;
	// the name, the state as a symbol (the reason on hover), the stops made
	bool bWarn = false;
	const FName St = StateIcon(T, bWarn);
	const FWbFont Ft = D.L.Head(GWbTicket ? 21.0f : 19.0f);     // round 2: the painting's tall stamped name
	const float Nw = D.TextBox(X, Y, 24.0f, TrainName(T.id), Ft, D.L.Ink);
	const FWbRect Sr(X + Nw + 8.0f, Y + 3.0f, 18.0f, 18.0f);
	if (FuelMark(T.id, Sr.X + 12.0f, Sr.Y + 9.5f, 26.0f, TEXT("train_fuel_mark"))) {}
	else if (!TrainStall(T.id, Sr.X + 11.0f, Sr.Y + 9.5f, 24.0f, TEXT("train_stall")))
	{
		BoldIcon(St, Sr.X, Sr.Y, 19.0f, bWarn ? D.L.Neg : St == FName(TEXT("running_v1")) ? D.L.Accent : D.L.Ink);
		Hint(Sr.Inset(-3.0f), TEXT("train_state"), Game->TrainStatusText(T));
	}
	// n5-first: a train that cannot do its job carries the mark on its card too (a click: the cure)
	if (const FWbTrainTrouble* Tt = Game->Chain().Trouble(T.id)) { H.TroubleBadge(*Tt, Sr.R() + 24.0f, Sr.Y + 9.5f, 28.0f, FName(*FString::Printf(TEXT("cure_%u"), T.id))); }
	{
		const FString Stops = FString::FromInt(int32(T.stops));
		const float Tw = D.TextW(Stops, D.L.Number(14.0f));
		const FWbRect Fr(X + Wd - Tw - 30.0f, Y + 2.0f, Tw + 24.0f, 20.0f);
		BoldIcon(TEXT("flag"), Fr.X, Fr.Y + 1.0f, 17.0f, D.L.Ink);
		D.TextBox(Fr.X + 22.0f, Fr.Y, 20.0f, Stops, D.L.Number(14.0f), D.L.Ink);
		Hint(Fr, TEXT("train_stops"), TEXT("Stops made"));
	}
	Y += 26.0f;
	// the route
	const std::vector<wbg::Order> O = C.orders(T.id);
	// s3c-track-d (the newcomer: Start and Copy moved under the pointer as stops were added): the route's room is kept
	// whether it has two stops, more, or none yet, so nothing under it moves when the first stops are added
	if (O.size() >= 2) { Route(X, Y, Wd, T, O); }
	Y += 44.0f;
	Y += 4.0f;
	// the facts: speed, power, weight
	{
		const float G = 7.0f, Fw = (Wd - 2 * G) / 3.0f;
		Fact(FWbRect(X, Y, Fw, 38.0f), FName(TEXT("speed")), FString::FromInt(T.top_speed_kmh), TEXT("Top speed (km/h)"));
		Fact(FWbRect(X + Fw + G, Y, Fw, 38.0f), TEXT("flame"), FString::FromInt(T.power_kw), TEXT("Power (kW)"));
		Fact(FWbRect(X + 2 * (Fw + G), Y, Fw, 38.0f), FName(TEXT("weight")), FString::FromInt(T.weight_t), TEXT("Weight (t)"));
		Y += 38.0f + 8.0f;
	}
	// what it carries: a chip per good, amount and room; a symbol while it loads or unloads. At the row's right end
	// what it burns: the flame, the fuel's picture and how much a minute; red at nought while it crawls
	const FWbTrainCargo Cg = Game->Chain().TrainCargo(T.id);
	const FWbAgeTrain Fu = WbAge::Train(Game, T.id);
	if (Fu.bBurns)
	{
		// as it runs now; while it stands (loading, at a signal) the figure it last ran at stays, so the number is steady
		static TMap<uint32, float> LastBurn;
		if (Fu.PerMinute > 0.0f) { LastBurn.Add(T.id, Fu.PerMinute); }
		const float* Was = LastBurn.Find(T.id);
		const float Burn = Fu.PerMinute > 0.0f ? Fu.PerMinute : Was ? *Was : 0.0f;
		const FString Rate = Fu.bCrawl ? FString(TEXT("0")) : Burn >= 10.0f || Burn == 0.0f ? FString::FromInt(FMath::RoundToInt(Burn)) : FString::Printf(TEXT("%.1f"), Burn);
		const float Cw = ChipW(Fu.FuelPicture, Rate, 26.0f);
		const FWbRect Fr(X + Wd - Cw - 22.0f - 18.0f, Y, Cw + 40.0f, 26.0f);
		BoldIcon(TEXT("flame"), Fr.X - 2.0f, Y + 3.0f, 20.0f, Fu.bCrawl ? D.L.Neg : D.L.Ink);
		Chip(Fr.X + 20.0f, Y, 26.0f, Fu.FuelPicture, Rate, Fu.bCrawl);
		D.Icon(TEXT("time"), Fr.R() - 14.0f, Y + 6.0f, 13.0f, D.L.Ink3);
		Hint(Fr, TEXT("train_fuel"), Fu.bCrawl ? TEXT("Out of coal: it crawls") : TEXT("Burns, a minute"));
		// how long the stock's fuel lasts at what every train burns now: a small gauge under the chip (full at ten
		// minutes and more, red when it runs low) and the minutes beside it
		{
			float Minutes = -1.0f;
			bool bLow = false, bEmpty = Fu.bCrawl;
			for (const FWbStockChip& Sc : Game->Chain().Stock()) { if (!Sc.bLocked && Sc.Good == Fu.Fuel) { Minutes = Sc.MinutesLeft; bLow = Sc.bLow; bEmpty |= Sc.bEmpty; } }
			const FWbRect Gr(Fr.X, Y + 27.0f, Fr.W, 3.0f);
			const float Full = bEmpty ? 0.0f : Minutes < 0.0f ? 1.0f : FMath::Clamp(Minutes / 10.0f, 0.05f, 1.0f);
			D.Fill(Gr, D.L.Trough, 1.5f);
			D.Fill(FWbRect(Gr.X, Gr.Y, Gr.W * Ease(TEXT("fuel_gauge"), T.id, Full, Full, 90.0f), Gr.H), bLow || bEmpty ? D.L.Neg : D.L.Accent, 1.5f);
			if (Minutes >= 0.0f && !bEmpty && Cg.Totals.Num() <= 1)
			{
				const FString Mn = FString::FromInt(FMath::RoundToInt(Minutes));
				const FWbFont Mf = D.L.Number(13.0f);
				const float Mw = D.TextW(Mn, Mf);
				const FWbRect Mr(Fr.X - Mw - 34.0f, Y, Mw + 26.0f, 26.0f);
				BoldIcon(TEXT("waiting_hourglass"), Mr.X, Y + 5.0f, 16.0f, bLow ? D.L.Neg : D.L.Ink2);
				D.TextBox(Mr.X + 20.0f, Y, 26.0f, Mn, Mf, bLow ? D.L.Neg : D.L.Ink);
				Hint(Mr, TEXT("train_fuel_left"), TEXT("Minutes of coal left in the stock"));
			}
		}
	}
	// (the row is always there, loaded or not, so the orders and buttons under it never move)
	if (Cg.Totals.Num() == 0) { Y += 26.0f + 8.0f; }
	if (Cg.Totals.Num() > 0)
	{
		float Cx = X;
		for (const FWbGoodCount& G : Cg.Totals)
		{
			Cx += Chip(Cx, Y, 26.0f, G.Picture, FString::Printf(TEXT("%d/%d"), G.Count, G.Cap)) + 6.0f;
		}
		if (Cg.State != EWbCargoState::Moving)
		{
			const FName Li = Cg.State == EWbCargoState::Unloading ? FName(TEXT("transfer")) : Cg.State == EWbCargoState::WaitingFull ? FName(TEXT("waiting_hourglass")) : FName(TEXT("transfer"));
			BoldIcon(Li, Cx + 2.0f, Y + 3.0f, 20.0f, D.L.Accent);
			Hint(FWbRect(Cx, Y, 24.0f, 26.0f), TEXT("train_cargo_state"), Cg.State == EWbCargoState::Unloading ? TEXT("Unloading") : Cg.State == EWbCargoState::WaitingFull ? TEXT("Waiting for a full load") : TEXT("Loading"));
		}
		Y += 26.0f + 8.0f;
	}
	// the round buttons: stop or start, turn, to the depot, follow, clone. s3c-track-d (the newcomer: three clicks on
	// Start and Copy hit "+" or nothing): above the orders, so a stop added or removed never moves them; everything
	// above them has a fixed height
	D.Leader(X, X + Wd, Y);     // ticket: a dotted rule (else the hair line)
	Y += 10.0f;
	{
		const bool bStopped = T.stopped || T.depot != 0;
		const float Rr = D.L.RoundSmall * 0.5f, Step = (Wd - 2 * Rr) / 4.0f;
		const float Cy = Y + Rr;
		// running: a red stop square; stopped: a teal play
		const FWbCol GoInk = bStopped ? D.L.Accent : D.L.Neg;
		Round(FName(TEXT("train_go")), X + Rr, Cy, Rr, bStopped ? FName(TEXT("play")) : FName(TEXT("stop_square")), false, true, bStopped ? TEXT("Start") : TEXT("Stop"), TEXT("Enter"), &GoInk);
		Round(FName(T.depot ? TEXT("off_turn") : TEXT("train_turn")), X + Rr + Step, Cy, Rr, TEXT("rotate"), false, !T.depot, TEXT("Turn round"));
		Round(FName(T.depot ? TEXT("off_depot") : TEXT("train_depot")), X + Rr + 2 * Step, Cy, Rr, TEXT("depot"), T.status == wbg::TrainStatus::HeadingDepot, !T.depot, TEXT("Send to depot"));
		Round(FName(T.depot ? TEXT("off_follow") : TEXT("train_follow")), X + Rr + 3 * Step, Cy, Rr, TEXT("eye"), Game->bFollow, !T.depot, TEXT("Follow"));
		Round(FName(TEXT("train_clone")), X + Rr + 4 * Step, Cy, Rr, TEXT("clone"), false, true, TEXT("Clone"));
		Y += 2 * Rr + 4.0f;
		// s3c (M16: train 2 copied before Signalling, Start pressed three times, no reason on the screen): a train that
		// waits says why right under its Start, in the words of the log
		// s3d-b (the newcomer: the add-stop button moved 30 px when this line came and went): a slot of a fixed height,
		// always there; a long reason (a jam's) takes a smaller face to fit it
		const FString Why = Game->Chain().TrainWaitReason(T.id);
		const float Slot = 48.0f;
		Y += 4.0f;
		if (!Why.IsEmpty())
		{
			const FString Tr = WbT(Why);
			auto Wrap = [&](const FWbFont& Wf) { TArray<FString> Words, Rows; Tr.ParseIntoArray(Words, TEXT(" ")); FString Cur; for (const FString& Wd2 : Words) { const FString Try = Cur.IsEmpty() ? Wd2 : Cur + TEXT(" ") + Wd2; if (!Cur.IsEmpty() && D.TextW(Try, Wf) > Wd) { Rows.Add(Cur); Cur = Wd2; } else { Cur = Try; } } if (!Cur.IsEmpty()) { Rows.Add(Cur); } return Rows; };
			GWbRawText = true;     // measured as it is: the pieces of a wrap are not texts of their own (no "untranslated" noise)
			FWbFont Wf = D.L.Name(11.5f);
			float Lh = 15.0f;
			TArray<FString> Rows = Wrap(Wf);
			if (Rows.Num() * Lh > Slot) { Wf = D.L.Name(10.0f); Rows = Wrap(Wf); Lh = FMath::Min(12.5f, Slot / FMath::Max(1, Rows.Num())); }
			float Ly = Y;
			for (const FString& Rw : Rows) { D.TextBox(X, Ly, Lh, Rw, Wf, D.L.Stamp, Wd + 2.0f, 0.0f); Ly += Lh; }
			GWbRawText = false;
		}
		Y += Slot + 4.0f;
		PayRow(FName(TEXT("train_clone")), X, Wd, X + Rr + 4 * Step, Y);
	}
	Y += 6.0f;
	D.Leader(X, X + Wd, Y);
	Y += 10.0f;
	// the orders: the station's picture, its name, the flags (full load, non-stop) that are clicked to toggle
	const bool bPicking = Game->Tools().GetTool() == EWbTool::Pick;
	if (O.size() > 0)
	{
		const float Rh = 40.0f;
		const FWbRect Box(X, Y, Wd, Rh * O.size() + 4.0f);
		D.Label(Box);
		Y += 2.0f;
		for (int32 i = 0; i < int32(O.size()); ++i)
		{
			const bool bDepot = O[i].kind == wbg::OrderKind::Depot;
			const bool bCur = i == T.current_order && T.order_count > 0;
			const FWbRect Rr(X + 2.0f, Y, Wd - 4.0f, Rh);
			Row(FName(*FString::Printf(TEXT("order_sel_%d"), i)), Rr, Game->SelOrder == i);
			if (i > 0) { if (GWbTicket) { D.Leader(X + 8.0f, X + Wd - 8.0f, Y); } else { D.Fill(FWbRect(X + 8.0f, Y, Wd - 16.0f, 1.0f), D.L.Edge); } }
			Pic(bDepot ? WbPic::Depot() : WbPic::Station(), FWbRect(X + 6.0f, Y + Rh * 0.5f - 29.0f, 58.0f, 58.0f));
			// ticket: a timetable row: the station's name in condensed capitals, a dotted leader to its buttons
			const float OrderNw = D.TextBox(X + 72.0f, Y, Rh, bDepot ? FString(TEXT("Depot")) : Game->StationName(O[i].target), GWbTicket ? FWbFont::Tight(14.0f, 0.0f, 600).Caps(0.04f) : F(600, 13.5f), D.L.Ink);
			// the flags, right to left: where it heads now, non-stop, full load
			float Fx = X + Wd - 26.0f;
			if (bCur) { BoldIcon(TEXT("arrow_right"), Fx + 1.0f, Y + (Rh - 18.0f) * 0.5f, 18.0f, D.L.Accent); }
			Fx -= 32.0f;
			if (!bDepot)
			{
				// a flag: set, a solid teal square with the symbol in white; not set, the symbol alone, quiet, in a thin ring
				auto Flag = [&](FName Id, FName Icon, bool bSet, const FString& TipName)
				{
					const FWbRect Fr(Fx, Y + (Rh - 28.0f) * 0.5f, 28.0f, 28.0f);
					const EWbLook Fs = H.Hit(Id, Fr, bSet, false);
					const bool bHov = Fs == EWbLook::Hover || Fs == EWbLook::Pressed;
					if (GWbTicket)
					{
						// ticket: set, a teal slip; not set, a quiet label
						if (bSet) { D.Ticket(Fr, bHov ? D.L.Accent.MulA(0.85f) : D.L.Accent, 2.5f, D.L.Accent, 0); }
						else { D.Ticket(Fr, bHov ? D.L.WellHover : D.L.CardSolid.MulA(0.6f), 2.5f, D.L.Edge, 0); }
					}
					else if (bSet) { D.Fill(Fr, bHov ? D.L.Accent.MulA(0.85f) : D.L.Accent, 6.0f); }
					else { D.Fill(Fr, bHov ? D.L.WellHover : D.L.CardSolid.MulA(0.6f), 6.0f); D.Stroke(Fr, D.L.Edge, 6.0f); }
					BoldIcon(Icon, Fr.X + 5.0f, Fr.Y + 5.0f, 18.0f, bSet ? FWbCol(1, 1, 1, 1) : bHov ? D.L.Ink2 : D.L.Ink3);
					Tip(Id, Fr, TipName, FString());
					Fx -= 34.0f;
				};
				Flag(FName(*FString::Printf(TEXT("order_nonstop_%d"), i)), FName(TEXT("non_stop")), O[i].non_stop, TEXT("Non-stop"));
				const FWbOrderFlags Fl = Game->Chain().OrderFlags(T.id, i);
				if (Fl.bCanFullLoad) { Flag(FName(*FString::Printf(TEXT("order_full_load_%d"), i)), TEXT("full_load"), Fl.bFullLoad, TEXT("Full load")); }
			}
			if (GWbTicket) { D.Leader(X + 72.0f + OrderNw + 8.0f, Fx + 34.0f - 8.0f, Y + Rh * 0.5f + 4.0f); }
			if (bCur) { D.Fill(FWbRect(X + 2.0f, Y + 7.0f, 2.5f, Rh - 14.0f), D.L.Accent, GWbTicket ? 0.0f : 1.0f); }
			Y += Rh;
		}
		Y += 2.0f + 6.0f;
	}
	// adding and removing orders: round buttons as large as the others, in a row of their own under the orders (add
	// picks stations on the map, as before; while it does, the station picture beside it pulses)
	{
		const bool bSel = Game->SelOrder >= 0 && Game->SelOrder < int32(O.size());
		const float Rr = D.L.RoundSmall * 0.5f;
		const float Cy = Y + Rr;
		Round(FName(TEXT("order_add")), X + Rr, Cy, Rr, TEXT("plus"), bPicking, true, bSel ? TEXT("Insert stop") : TEXT("Add stop"), TEXT("Ins"));
		if (bPicking)
		{
			const float A = 0.55f + 0.45f * FMath::Sin(float(H.Now) * 5.0f);
			BoldIcon(TEXT("arrow_right"), X + 2 * Rr + 10.0f, Cy - 9.0f, 18.0f, D.L.Accent.MulA(A));
			Pic(WbPic::Station(), FWbRect(X + 2 * Rr + 32.0f, Cy - 26.0f, 52.0f, 52.0f), A);
		}
		Round(FName(O.empty() ? TEXT("off_skip") : TEXT("order_skip")), X + Wd - 3 * Rr - 10.0f, Cy, Rr, TEXT("fast"), false, !O.empty(), TEXT("Skip to the next order"));
		Round(FName(O.empty() ? TEXT("off_del") : TEXT("order_del")), X + Wd - Rr, Cy, Rr, TEXT("trash"), false, !O.empty(), TEXT("Delete order"), TEXT("Del"));
		Y += 2 * Rr + 10.0f;
	}
}

void FWbPanels::PayRow(FName For, float X, float Wd, float Cx, float& Y)
{
	// 3b : the wait's answer on the button it belongs to, inside the card (it hung under the
	// card's edge before): the good's picture, the two numbers, the bar filling; at a refused click one clear bump
	const FWbGuide& Gd = Game->Chain().Guide();
	if (Gd.PayFor != For || Gd.PayGood < 0) { return; }
	const FWbGood* G = Game->Chain().Good(Gd.PayGood);
	if (!G) { return; }
	const FWbFont Nf = D.L.Number(13.0f);
	const FString Txt = FWbDraw::Num(Gd.PayHave) + TEXT(" / ") + FWbDraw::Num(Gd.PayNeed);
	const float Ps = 22.0f, Tw = D.TextW(Txt, Nf), Rw = Ps + 5.0f + Tw + 12.0f, Rh = Ps + 10.0f;
	const float Age = float(FPlatformTime::Seconds() - H.ShortPopTime);
	const float Bump = H.ShortGoods.Contains(Gd.PayGood) && Age >= 0.0f && Age < 0.4f ? 1.0f + 0.22f * FMath::Sin(PI * Age / 0.4f) : 1.0f;
	const FWbRect R0(FMath::Clamp(Cx - Rw * 0.5f, X, X + Wd - Rw), Y + 2.0f, Rw, Rh);
	D.PushXf(FVector2f(0.0f, 0.0f), Bump, FVector2f(R0.X + R0.W * 0.5f, R0.Y + R0.H * 0.5f), 1.0f);
	// a small notch pointing up at the button
	D.Lines({ FVector2f(Cx - 5.0f, R0.Y + 0.5f), FVector2f(Cx, R0.Y - 4.5f), FVector2f(Cx + 5.0f, R0.Y + 0.5f) }, D.L.Neg.MulA(0.8f), 1.5f);
	D.Fill(R0, D.L.CardSolid, 4.0f);
	D.Stroke(R0, D.L.Neg.MulA(0.8f), 4.0f, 1.5f, false);
	D.PictureOr(G->Picture, TEXT("goods"), FWbRect(R0.X + 6.0f, R0.Y + 3.0f, Ps, Ps));
	D.TextBox(R0.X + 6.0f + Ps + 5.0f, R0.Y + 3.0f, Ps, Txt, Nf, D.L.Ink, Tw + 1.0f, 0.0f);
	const float Fr = Gd.PayNeed > 0 ? FMath::Clamp(float(Gd.PayHave) / float(Gd.PayNeed), 0.0f, 1.0f) : 1.0f;
	const FWbRect Bg(R0.X + 6.0f, R0.B() - 6.0f, R0.W - 12.0f, 3.0f);
	D.Fill(Bg, D.L.Neg.MulA(0.18f), 1.5f);
	D.Fill(FWbRect(Bg.X, Bg.Y, Bg.W * Fr, Bg.H), D.L.Neg, 1.5f);
	D.PopXf();
	Y += Rh + 6.0f;
}

void FWbPanels::Depot(const FWbRect& R, float& Y)
{
	wbg::Core& C = Game->Core();
	const wbg::DepotView Dv = C.depot_view(Game->PanelId);
	if (!Dv.id) { return; }
	const std::vector<uint32> In = C.trains_in_depot(Dv.id);
	const float X = R.X + Pad, Wd = R.W - 2 * Pad;
	Header(R, Y + 8.0f);
	Y += 10.0f;
	// the depot's picture and its number, the trains inside as a count
	Pic(WbPic::Depot(), FWbRect(X - 4.0f, Y + 16.0f - 30.0f, 60.0f, 60.0f), 1.0f, true);
	D.TextBox(X + 60.0f, Y + 4.0f, 24.0f, FString::Printf(TEXT("Depot %u"), Dv.id), D.L.Head(18.0f), D.L.Ink);
	Y += 32.0f + 10.0f;
	uint32 Sel = 0;
	for (uint32 Id : In) { if (Id == Game->DepotSel) { Sel = Id; } }
	// the round buttons: buy (opens the tray), start, the train's panel, sell, sell the last wagon, clone
	{
		const bool bHave = Sel != 0;
		const wbg::TrainInfo S = bHave ? C.train(Sel) : wbg::TrainInfo();
		const float Rr = D.L.RoundSmall * 0.5f, Step = (Wd - 2 * Rr) / 5.0f, Cy = Y + Rr;
		// no train anywhere yet and the tray shut: the "+" pulses (playtest 2a, finding 6)
		bool bAnyTrain = false;
		for (const wbg::TrainInfo& Ti : C.train_infos()) { bAnyTrain |= Ti.has_engine; }
		if (!bAnyTrain && !Game->bBuyList)
		{
			const float A = 0.5f + 0.5f * FMath::Sin(float(H.Now) * 4.0f);
			for (const FWbShadowLayer& L : D.L.PulseGlow) { FWbShadowLayer G = L; G.C = G.C.MulA(A); D.Shadow(FWbRect(X, Cy - Rr, 2 * Rr, 2 * Rr), G, Rr); }
		}
		Round(FName(TEXT("depot_new")), X + Rr, Cy, Rr, TEXT("plus"), Game->bBuyList, true, TEXT("New vehicle"));
		Round(FName(bHave && S.has_engine ? TEXT("depot_go") : TEXT("off_go")), X + Rr + Step, Cy, Rr, TEXT("play"), false, bHave && S.has_engine, TEXT("Start"));
		Round(FName(bHave && S.has_engine ? TEXT("depot_open") : TEXT("off_open")), X + Rr + 2 * Step, Cy, Rr, TEXT("lines"), false, bHave && S.has_engine, TEXT("Orders"));
		Round(FName(bHave ? TEXT("depot_sell") : TEXT("off_sell")), X + Rr + 3 * Step, Cy, Rr, TEXT("trash"), false, bHave, TEXT("Sell"));
		Round(FName(bHave && S.vehicles.size() > 1 ? TEXT("depot_sell_last") : TEXT("off_sell_last")), X + Rr + 4 * Step, Cy, Rr, TEXT("minus"), false, bHave && S.vehicles.size() > 1, TEXT("Sell the last wagon"));
		Round(FName(bHave && S.has_engine ? TEXT("depot_clone") : TEXT("off_clone")), X + Rr + 5 * Step, Cy, Rr, TEXT("clone"), false, bHave && S.has_engine, TEXT("Clone"));
		Y += 2 * Rr + 8.0f;
		{ const float Y0 = Y; PayRow(FName(TEXT("depot_clone")), X, Wd, X + Rr + 5 * Step, Y); if (Y > Y0) { Y += 2.0f; } }
	}
	if (Game->bBuyList)
	{
	// the buy tray: a picture tile per vehicle, its cost in goods chips under it (nothing when free), a padlock on
	// what research has not opened
	D.Leader(X, X + Wd, Y);
	Y += 10.0f;
	const int32 Cols = 3;
	const float G = 8.0f, Tw = (Wd - G * (Cols - 1)) / Cols, Th = D.L.TileH;
	int32 i = 0;
	float RowY = Y;
	const wbg::VehicleModel* HoverM = nullptr;
	FWbLock HoverLk;
	FWbRect HoverR;
	// step 4a (decision 6): in the third age its engines head the list (the Wagtail first, padlocked with its node's
	// deed bars from the turn on), then the rest in the core's order
	TArray<const wbg::VehicleModel*> Models;
	for (const wbg::VehicleModel& M : wbg::Core::vehicle_models()) { Models.Add(&M); }
	if (Game->Chain().Age() >= 2) { Models.StableSort([](const wbg::VehicleModel& A, const wbg::VehicleModel& B) { return wbg::is_diesel(A.kind) && !wbg::is_diesel(B.kind); }); }
	for (const wbg::VehicleModel* Mp : Models)
	{
		const wbg::VehicleModel& M = *Mp;
		// 2b: a later age's vehicle is not offered yet (the chain's table says which belong to this age)
		if (const FWbVehicleInfo* Vi = Game->Chain().Vehicle(uint8(M.kind))) { if (!Vi->bInAge) { continue; } }
		const int32 Cx = i % Cols;
		if (Cx == 0 && i > 0) { RowY += Th + G; }
		const float Tx = X + Cx * (Tw + G);
		const FName Id(*FString::Printf(TEXT("buy_%d"), int32(M.kind)));
		const FWbLock Lk = Game->Chain().Lock(Id);
		TArray<FWbChipPart> Parts;
		const FWbCost Cost = Game->Chain().VehicleCost(uint8(M.kind));
		// step 3 round 2 (the newcomer's finding 9): a locked vehicle shows the research it waits for (the node's
		// picture), not a price that reads as one to pay
		if (Lk.bLocked && !Lk.NodePicture.IsNone()) { Parts.Add(FWbChipPart(Lk.NodePicture, FString())); }
		else if (Cost.bValid && !Cost.bFree) { for (const FWbGoodCount& Nd : Cost.Needs) { Parts.Add(FWbChipPart(Nd.Picture, FWbDraw::Num(Nd.Count), Nd.Cap < Nd.Count)); } }
		const FWbRect Tr(Tx, RowY, Tw, Th);
		// the hover is a card of pictures (BuyCard), not a line of words
		if (Tile(Id, Tr, FName(*(TEXT("pic_") + WbPic::Vehicle(M.kind).ToString())), false, Lk.bLocked, FString(), Parts)) { HoverM = &M; HoverLk = Lk; HoverR = Tr; }
		// step 4a (decision 6): a locked vehicle of the age being played carries its node's deeds as small bars along
		// the tile's foot, filling as they are done (one bar a deed)
		if (Lk.bLocked && Game->Chain().Age() >= 2)
		{
			const FWbNode* Nd = nullptr;
			for (const FWbNode& Nx : Game->Chain().Nodes()) { if (Nx.Id == Lk.Node) { Nd = &Nx; } }
			if (Nd && Nd->Age == Game->Chain().Age() && Nd->Deeds.Num() > 0)
			{
				const int32 Nb = Nd->Deeds.Num();
				const float Bw = (Tr.W - 16.0f - (Nb - 1) * 4.0f) / Nb;
				for (int32 k = 0; k < Nb; ++k)
				{
					const FWbDeed& Dd = Nd->Deeds[k];
					const float Fr = Dd.bDone ? 1.0f : Dd.Need > 0 ? FMath::Clamp(float(Dd.Have) / float(Dd.Need), 0.0f, 1.0f) : 0.0f;
					const FWbRect Bg(Tr.X + 8.0f + k * (Bw + 4.0f), Tr.B() - 6.0f, Bw, 3.0f);
					D.Fill(Bg, D.L.Accent.MulA(0.18f), 1.5f);
					D.Fill(FWbRect(Bg.X, Bg.Y, Bg.W * Fr, Bg.H), D.L.Accent, 1.5f);
				}
			}
		}
		// step 3 round 2 (the second tester's moment 1): a price the stock cannot pay: how much of it the stock holds, as
		// a red bar along the tile's foot (51 of 120: a bar 43 % full), and the short good's well on the tray pulses
		if (!Lk.bLocked && Cost.bValid && !Cost.bAffordable)
		{
			float Fr = 1.0f;
			for (const FWbGoodCount& Nd : Cost.Needs) { if (Nd.Count > 0) { Fr = FMath::Min(Fr, float(Nd.Cap) / float(Nd.Count)); } }
			const FWbRect Bg(Tr.X + 8.0f, Tr.B() - 6.0f, Tr.W - 16.0f, 3.0f);
			D.Fill(Bg, D.L.Neg.MulA(0.18f), 1.5f);
			D.Fill(FWbRect(Bg.X, Bg.Y, Bg.W * FMath::Clamp(Fr, 0.0f, 1.0f), Bg.H), D.L.Neg, 1.5f);
			if (Tr.Contains(H.MouseRef)) { H.ShortGoods.Reset(); for (const FWbGoodCount& Ms : Cost.Missing) { H.ShortGoods.Add(Ms.Good); } H.ShortAt = FPlatformTime::Seconds() - 2.0; }
		}
		{
			// what a wagon carries, as the good's picture in the tile's corner (playtest 2a, finding 5)
			uint8 Good = 0; int32 Capacity = 0;
			if (wbg::Core::vehicle_carries(M.kind, Good, Capacity) && Capacity > 0)
			{
				// round 2 (the second tester's moment 4: clay wagons read as open wagons, ore as clay): larger, on a light disc
				if (const FWbGood* Gd = Game->Chain().Good(Good))
				{
					const FWbRect Gr(Tr.X + 4.0f, Tr.Y + 4.0f, 36.0f, 36.0f);
					D.Fill(Gr, D.L.CardSolid.WithA(0.9f), 18.0f);
					D.Stroke(Gr, D.L.Edge, 18.0f, 1.0f, false);
					Pic(Gd->Picture, Gr.Inset(3.0f), 1.0f, true, Lk.bLocked);
				}
			}
			// an engine that burns a good from the stock: the flame and the fuel's picture in the same corner
			FName FuelPic;
			if (M.engine && WbAge::Burns(Game, uint8(M.kind), FuelPic))
			{
				BoldIcon(TEXT("flame"), Tr.X + 6.0f, Tr.Y + 9.0f, 16.0f, Lk.bLocked ? D.L.Ink3 : D.L.Ink2);
				Pic(FuelPic, FWbRect(Tr.X + 23.0f, Tr.Y + 5.0f, 24.0f, 24.0f), 1.0f, true, Lk.bLocked);
			}
		}
		++i;
	}
	Y = RowY + Th + 10.0f;
	if (HoverM) { BuyCard(*HoverM, HoverLk, HoverR, R.X - 12.0f); }
	}
	// (last in the card: a train that comes in or leaves moves no button and no buy tile above it)
	// the trains inside, as picture strips
	if (In.size() > 0)
	{
		const float Rh = 42.0f;
		const FWbRect Box(X, Y, Wd, Rh * In.size() + 4.0f);
		D.Label(Box);
		Y += 2.0f;
		for (uint32 Id : In)
		{
			const wbg::TrainInfo T = C.train(Id);
			const FWbRect Rr(X + 2.0f, Y, Wd - 4.0f, Rh);
			Row(FName(*FString::Printf(TEXT("depot_sel_%u"), Id)), Rr, Id == Sel, T.has_engine ? TrainName(Id) : FString(TEXT("Wagons")));
			TArray<FWbRect> Rects;
			Strip(X + 10.0f, Y + 6.0f, Rh - 12.0f, SidePics(T), Wd - 56.0f - (Game->Chain().Troubles().Contains(Id) ? 48.0f : 0.0f), T.has_engine ? 1.0f : 0.55f, false, &Rects);
			WrongWagons(T, Rects, true, false);
			if (T.has_engine)
			{
				bool bWarn = false;
				const FName St = T.stopped ? FName(TEXT("stop")) : StateIcon(T, bWarn);
				BoldIcon(St, X + Wd - 30.0f, Y + (Rh - 18.0f) * 0.5f, 18.0f, bWarn ? D.L.Neg : D.L.Ink);
			}
			Y += Rh;
		}
		Y += 2.0f + 8.0f;
	}
}

extern FName GWbResearchFocus;     // Ui/WbResearchUi.cpp: the node a locked thing's click shows
extern double GWbResearchFocusAt;

void FWbPanels::BuyCard(const wbg::VehicleModel& M, const FWbLock& Lk, const FWbRect& Tile, float Right)
{
	const float Cw = 300.0f, P = 14.0f;
	// laid out first, then drawn: its height is known only after the rows
	const int32 At = D.Hole(10);     // the card's commands (shadows, face, edges) go in front of its rows
	const float X0 = Right - Cw, Y0 = FMath::Clamp(Tile.Y - 20.0f, 20.0f, H.H - 320.0f);
	float Y = Y0 + P;
	const float X = X0 + P, Wd = Cw - 2 * P;
	if (Lk.bLocked)
	{
		// locked: the node that opens it, its picture, its deeds as picture, bar and numbers; a click shows it in the tree
		const FWbNode* N = nullptr;
		for (const FWbNode& Nd : Game->Chain().Nodes()) { if (Nd.Id == Lk.Node) { N = &Nd; } }
		GWbResearchFocus = Lk.Node; GWbResearchFocusAt = FPlatformTime::Seconds();
		Pic(FName(*(TEXT("pic_") + WbPic::Vehicle(M.kind).ToString())), FWbRect(X, Y, 76.0f, 64.0f), 1.0f, false, true);
		D.Padlock(X + 38.0f, Y + 32.0f, 20.0f);
		BoldIcon(TEXT("arrow_right"), X + 84.0f, Y + 22.0f, 20.0f, D.L.Ink2);
		Pic(N ? N->Picture : Lk.NodePicture, FWbRect(X + 112.0f, Y - 6.0f, Wd - 112.0f, 76.0f));
		Y += 72.0f;
		if (N)
		{
			D.TextBox(X, Y, 20.0f, N->Name, D.L.Name(14.0f), D.L.Ink, Wd, 0.5f);
			Y += 26.0f;
			for (const FWbDeed& Dd : N->Deeds)
			{
				const float Dh = 24.0f;
				Pic(Dd.Picture, FWbRect(X, Y, Dh, Dh));
				const FString Nums = FString::Printf(TEXT("%s / %s"), *FWbDraw::Num(Dd.Have), *FWbDraw::Num(Dd.Need));
				const FWbFont Nf = D.L.Number(13.0f);
				const float Nw = D.TextW(Nums, Nf);
				D.Progress(FWbRect(X + Dh + 8.0f, Y + (Dh - D.L.ProgressH) * 0.5f, Wd - Dh - 16.0f - Nw, D.L.ProgressH), Dd.Need > 0 ? float(Dd.Have) / Dd.Need : 0.0f);
				D.TextBox(X + Wd - Nw, Y, Dh, Nums, Nf, Dd.bDone ? D.L.Accent : D.L.Ink);
				Y += Dh + 6.0f;
			}
		}
	}
	else
	{
		// open: the vehicle large, its facts as symbol and number, what it carries and how much
		Pic(FName(*(TEXT("pic_") + WbPic::Vehicle(M.kind).ToString())), FWbRect(X, Y - 6.0f, Wd, 120.0f));
		Y += 118.0f;
		D.TextBox(X, Y, 20.0f, WbT(UTF8_TO_TCHAR(M.name.c_str())), D.L.Name(14.0f), D.L.Ink, Wd, 0.5f);
		Y += 28.0f;
		TArray<TPair<FName, FString>> Facts;
		if (M.engine)
		{
			Facts.Add({ TEXT("speed"), FString::FromInt(M.top_speed_kmh) });
			Facts.Add({ TEXT("flame"), FString::FromInt(M.power_kw) });
		}
		Facts.Add({ TEXT("weight"), FString::FromInt(M.weight_t) });
		const float G = 6.0f, Fw = (Wd - G * 2) / 3.0f;
		float Fx = X;
		for (const TPair<FName, FString>& F : Facts) { Fact(FWbRect(Fx, Y, Fw, 36.0f), F.Key, F.Value, FString()); Fx += Fw + G; }
		uint8 Good = 0; int32 Capacity = 0;
		if (wbg::Core::vehicle_carries(M.kind, Good, Capacity) && Capacity > 0)
		{
			const FWbGood* Gd = Game->Chain().Good(Good);
			if (Gd) { Chip(Fx, Y + 5.0f, 26.0f, Gd->Picture, FString::FromInt(Capacity)); }
		}
		Y += 36.0f + 8.0f;
		// what an engine burns from the stock: the flame, the fuel and how much a minute in steam (the clock, as on a
		// train's card)
		FName FuelPic;
		if (M.engine && WbAge::Burns(Game, uint8(M.kind), FuelPic))
		{
			const FWbVehicleInfo* Vi = Game->Chain().Vehicle(uint8(M.kind));
			const FString Rate = Vi ? FString::FromInt(FMath::RoundToInt(Vi->BurnPerMinute)) : FString();
			const float Lw = 24.0f + ChipW(FuelPic, Rate, 28.0f) + 6.0f + 14.0f;
			float Bx = X + (Wd - Lw) * 0.5f;
			BoldIcon(TEXT("flame"), Bx, Y + 4.0f, 20.0f, D.L.Ink);
			Bx += 24.0f;
			Bx += Chip(Bx, Y, 28.0f, FuelPic, Rate) + 6.0f;
			D.Icon(TEXT("time"), Bx, Y + 7.0f, 14.0f, D.L.Ink3);
			Y += 28.0f + 8.0f;
		}
	}
	const FWbRect Full(X0, Y0, Cw, Y - Y0 + P - 6.0f);
	D.FillHole(At);
	D.Card(Full, -1.0f, true);
	D.EndHole();
}

void FWbPanels::Station(const FWbRect& R, float& Y)
{
	wbg::Core& C = Game->Core();
	const uint32 Id = Game->PanelId;
	int32 Tiles = 0;
	TSet<int32> Rows;
	for (const wbg::StationView& V : C.station_views())
	{
		if (V.id != Id) { continue; }
		Tiles = int32(V.tiles.size());
		for (const wbg::PlatformView& P : V.tiles) { Rows.Add(P.row); }
	}
	const float X = R.X + Pad, Wd = R.W - 2 * Pad;
	Header(R, Y + 8.0f);
	Y += 10.0f;
	// the station's picture and its name (a click on the pencil renames it)
	Pic(WbPic::Station(), FWbRect(X - 4.0f, Y + 16.0f - 30.0f, 60.0f, 60.0f), 1.0f, true);
	if (Game->bRenaming)
	{
		const FWbRect Wr(X + 58.0f, Y + 4.0f, Wd - 58.0f - 84.0f, 24.0f);
		D.Fill(Wr, FWbCol(1, 1, 1, 0.9f), 4.0f);
		D.Stroke(Wr, D.L.Accent, 4.0f);
		const float Tw = D.TextBox(Wr.X + 6.0f, Wr.Y, Wr.H, Game->RenameText, F(600, 13.5f), D.L.Ink);
		if (FMath::Fmod(H.Now, 1.0) < 0.6) { D.Fill(FWbRect(Wr.X + 7.0f + Tw, Wr.Y + 4.0f, 1.0f, Wr.H - 8.0f), D.L.Ink); }
		Round(FName(TEXT("rename_ok")), Wr.R() + 16.0f, Wr.Y + 12.0f, 12.0f, TEXT("check"), false, true, TEXT("Save the name"), TEXT("Enter"));
		Round(FName(TEXT("rename_cancel")), Wr.R() + 44.0f, Wr.Y + 12.0f, 12.0f, TEXT("close"), false, true, TEXT("Cancel"), TEXT("Esc"));
	}
	else
	{
		const float Nw = D.TextBox(X + 58.0f, Y + 4.0f, 24.0f, Game->StationName(Id), D.L.Head(18.0f), D.L.Ink);
		Round(FName(TEXT("station_rename")), FMath::Min(X + 58.0f + Nw + 18.0f, X + Wd - 40.0f), Y + 16.0f, 10.0f, TEXT("edit"), false, true, TEXT("Rename"));
	}
	Y += 32.0f + 8.0f;
	// its size: tracks and platform tiles, as symbols and numbers
	{
		float Fx = X;
		auto Small = [&](FName Icon, int32 N, const FString& Tip)
		{
			const FString S = FString::FromInt(N);
			const float Tw = D.TextW(S, FWbFont::Tight(12.0f));
			D.Icon(Icon, Fx, Y + 1.0f, 15.0f, D.L.Ink2);
			D.TextBox(Fx + 19.0f, Y, 17.0f, S, FWbFont::Tight(12.0f), D.L.Ink);
			Hint(FWbRect(Fx, Y, Tw + 20.0f, 17.0f), FName(*(TEXT("st_") + Icon.ToString())), Tip);
			Fx += Tw + 34.0f;
		};
		Small(TEXT("track"), Rows.Num(), TEXT("Tracks"));
		Small(TEXT("station_parts"), Tiles, TEXT("Platform tiles"));
		Y += 17.0f + 10.0f;
	}
	// what waits there, and what it reaches (the camp or sawmill as a picture)
	const FWbSite* Site = Game->Chain().Site(EWbSiteKind::Station, Id);
	// (the row is always there: goods come and go, and no control under it may move when they do)
	{
		const bool bAny = Site && Site->Waiting.Num() > 0;
		D.Icon(TEXT("cargo_waiting"), X, Y + 5.0f, 16.0f, bAny ? D.L.Ink2 : D.L.Ink3.MulA(0.6f));
		Hint(FWbRect(X, Y, 20.0f, 26.0f), TEXT("st_waiting"), TEXT("Waiting here"));
		float Cx = X + 26.0f;
		if (bAny) { for (const FWbGoodCount& G : Site->Waiting) { Cx += Chip(Cx, Y, 26.0f, G.Picture, FString::FromInt(G.Count)) + 6.0f; } }
		Y += 26.0f + 10.0f;
	}
	if (Site && Site->Linked.Num() > 0)
	{
		D.Icon(TEXT("catchment"), X, Y + 10.0f, 16.0f, D.L.Ink2);
		Hint(FWbRect(X, Y, 20.0f, 36.0f), TEXT("st_reach"), TEXT("Within reach"));
		float Cx = X + 26.0f;
		const TArray<FWbSite>& All = Game->Chain().Sites();
		for (int32 L : Site->Linked)
		{
			if (!All.IsValidIndex(L)) { continue; }
			const FWbSite& S = All[L];
			const FWbRect Tr(Cx, Y, 64.0f, 36.0f);
			D.Label(Tr);     // ticket: a luggage label
			Pic(S.Picture, FWbRect(Tr.X + 4.0f, Tr.Y + Tr.H * 0.5f - 28.0f, Tr.W - 8.0f, 56.0f));
			Hint(Tr, FName(*FString::Printf(TEXT("st_site_%d"), L)), S.Name);
			Cx += 70.0f;
			if (Cx + 64.0f > X + Wd) { break; }
		}
		Y += 36.0f + 10.0f;
	}
	// 2b: the town whose houses it reaches (a click opens the town's card), its passengers waiting as a bar
	if (Site && Site->Town)
	{
		FWbAgeTown Tn;
		if (WbAge::Town(Game, Site->Town, Tn))
		{
			const float Rh = 40.0f;
			Row(FName(*FString::Printf(TEXT("open_town_%u"), Tn.Id)), FWbRect(X - 4.0f, Y, Wd + 8.0f, Rh), false, Tn.Name);
			Pic(Tn.Picture.IsNone() ? FName(TEXT("pic_town")) : Tn.Picture, FWbRect(X, Y + 3.0f, 34.0f, 34.0f));
			const float Nw = D.TextBox(X + 44.0f, Y, Rh, Tn.Name, F(600, 13.5f), D.L.Ink);
			if (Site->PassengerCap > 0)
			{
				const FString Nums = FString::Printf(TEXT("%d / %d"), Site->Passengers, Site->PassengerCap);
				const FWbFont Nf = D.L.Number(12.5f);
				const float Tw = D.TextW(Nums, Nf), Bx = X + 44.0f + Nw + 12.0f;
				if (X + Wd - Tw - 8.0f - Bx > 30.0f) { Bar(FWbRect(Bx, Y + (Rh - D.L.ProgressH) * 0.5f, X + Wd - Tw - 8.0f - Bx, D.L.ProgressH), float(Site->Passengers) / float(Site->PassengerCap), TEXT("st_people"), Id); }
				D.TextBox(X + Wd - Tw, Y, Rh, Nums, Nf, D.L.Ink);
			}
			Y += Rh + 6.0f;
		}
	}
	// the trains that call here
	const std::vector<uint32> Calling = C.trains_calling_at(Id);
	if (Calling.size() > 0)
	{
		D.Leader(X, X + Wd, Y);
		Y += 6.0f;
		for (uint32 Tid : Calling)
		{
			const wbg::TrainInfo T = C.train(Tid);
			const float Rh = 42.0f;
			Row(FName(*FString::Printf(TEXT("open_train_%u"), Tid)), FWbRect(X - 4.0f, Y, Wd + 8.0f, Rh), false, TrainName(Tid));
			Strip(X + 2.0f, Y + 6.0f, Rh - 12.0f, SidePics(T), Wd - 44.0f);
			bool bWarn = false;
			const FName St = StateIcon(T, bWarn);
			const FWbRect Ir(X + Wd - 24.0f, Y + (Rh - 18.0f) * 0.5f, 18.0f, 18.0f);
			if (FuelMark(Tid, Ir.X + 9.0f, Ir.Y + 9.0f, 26.0f, FName(*FString::Printf(TEXT("fuel_st_%u"), Tid)))) {}
			else if (!TrainStall(Tid, Ir.X + 9.0f, Ir.Y + 9.0f, 24.0f, FName(*FString::Printf(TEXT("stall_st_%u"), Tid)))) { BoldIcon(St, Ir.X, Ir.Y, 18.0f, bWarn ? D.L.Neg : D.L.Ink); }
			Y += Rh;
		}
		Y += 2.0f;
	}
}

// ------------------------------------------------------------------------------------------------ the age's cards (n3 ui-age)

float FWbPanels::Portrait(const FWbRect& R, FName Picture, int32 Kind, uint32 Id)
{
	// the card's picture: a wide window on the thing itself (ui-alive's live window where it has one for this thing; the
	// model's still picture until then), in a well with the hair edge
	D.Fill(R, D.L.Well, GWbTicket ? 0.0f : D.L.Radius - 2.0f);
	{
		const float S = FMath::Min(R.H * 1.18f, R.W);
		D.PushClip(R);
		Pic(Picture, FWbRect(R.X + (R.W - S) * 0.5f, R.Y + (R.H - S) * 0.5f, S, S));
		D.PopClip();
	}
	LiveWindow(R, Kind, Id);
	if (GWbTicket)
	{
		// ticket: the window framed as a picture printed on the card: a dark hair edge and a printed rule round it
		// round 2: a heavier double frame, as the painting's (a dark line on the picture, a band of card, a second line)
		D.Stroke(R, D.L.Rule.WithA(0.85f), 0.0f, 1.5f, false);
		D.Stroke(R.Inset(-4.0f), D.L.Rule.WithA(0.7f), 0.0f);
	}
	else { D.Stroke(R, D.L.Edge, D.L.Radius - 2.0f); }
	return R.H;
}

void FWbPanels::Pile(float X, float Y, float Wd, const FWbGoodCount& G, bool bShort, int64 KeyA, int64 KeyB)
{
	// a pile as a bar: the good's picture, how full, the count over the most it holds
	const float Ph = 26.0f;
	Pic(G.Picture, FWbRect(X, Y, Ph, Ph), 1.0f, true, bShort && G.Count == 0);
	const FString Nums = G.Cap > 0 ? FString::Printf(TEXT("%s / %s"), *FWbDraw::Num(G.Count), *FWbDraw::Num(G.Cap)) : FWbDraw::Num(G.Count);
	const FWbFont Nf = D.L.Number(13.0f);
	const float Nw = FMath::Max(58.0f, D.TextW(Nums, Nf));
	const FWbRect Br(X + Ph + 8.0f, Y + (Ph - D.L.ProgressH) * 0.5f, Wd - Ph - 16.0f - Nw, D.L.ProgressH);
	if (G.Cap > 0) { Bar(Br, float(G.Count) / float(G.Cap), TEXT("pile"), KeyA, KeyB); }
	if (bShort && G.Count == 0) { D.Stroke(Br.Inset(-1.0f), D.L.Neg.MulA(0.7f), Br.H * 0.5f + 1.0f, 1.0f); }
	D.TextBox(X + Wd - Nw, Y, Ph, Nums, Nf, bShort && G.Count == 0 ? D.L.Neg : D.L.Ink, Nw, 1.0f);
}

bool FWbPanels::Link(const FWbRect& R, FName Picture, bool bThere, FName TipId, const FString& TipLine, FName ClickId)
{
	// one thing a place needs (an input, a station, a train): there, its picture with a small teal tick; missing, the
	// picture as a ghost in a warm ring with a plus, breathing softly: the thing to add
	const bool bClick = !bThere && !ClickId.IsNone();
	const EWbLook Ls = bClick ? H.Hit(ClickId, R, false, false) : EWbLook::Normal;
	const bool bHov = Ls == EWbLook::Hover || Ls == EWbLook::Pressed;
	const float Rw = GWbTicket ? 2.0f : D.L.RadiusWell + 1.0f;     // n5-ticket: cut corners
	if (bThere)
	{
		D.Fill(R, D.L.Well, Rw);
		D.Stroke(R, D.L.Edge, Rw);
		Pic(Picture, R.Inset(3.0f));
		const FWbRect Td(R.R() - 13.0f, R.B() - 13.0f, 16.0f, 16.0f);
		D.DoneMark(Td.X + 8.0f, Td.Y + 8.0f, 8.0f);     // n5-ticket: the shared mark
	}
	else
	{
		const float A = 0.6f + 0.4f * FMath::Sin(float(H.Now) * 3.2f);
		D.Fill(R, bHov ? D.L.WellHover : FWbCol::Mix(D.L.CardSolid, D.L.Neg, 0.07f), Rw);
		D.Stroke(R, D.L.Neg.MulA(0.45f + 0.45f * A), Rw, 1.5f, false);
		Pic(Picture, R.Inset(3.0f), 0.62f, false, true);
		const FWbRect Td(R.R() - 13.0f, R.B() - 13.0f, 16.0f, 16.0f);
		D.Fill(Td, D.L.Neg, 8.0f);
		BoldIcon(TEXT("plus"), Td.X + 3.0f, Td.Y + 3.0f, 10.0f, FWbCol(1, 1, 1, 1));
	}
	if (!TipId.IsNone() && !TipLine.IsEmpty()) { Tip(bClick ? ClickId : TipId, R, TipLine, FString()); }
	return bHov;
}

void FWbPanels::WorksCard(const FWbRect& R, float& Y)
{
	// a source (camp, coal pit, ore mine) or a works (sawmill, ironworks): its picture, what goes in and what comes
	// out with the rate, its piles as bars, what it has made, the links it needs (each input, a station, a train: the
	// missing one a ghost with a plus), the stations that serve it. No sentence: a name, numbers, pictures.
	const FWbChain& Ch = Game->Chain();
	const FWbSite* S = Ch.Site(EWbSiteKind::Camp, Game->PanelId);
	if (!S) { S = Ch.Site(EWbSiteKind::Works, Game->PanelId); }
	if (!S) { return; }
	const float X = R.X + Pad, Wd = R.W - 2 * Pad;
	const float Y0 = Y;
	Y += 12.0f;
	Y += Portrait(FWbRect(X, Y, Wd, 132.0f), S->Picture, int32(S->Kind), S->Id) + 10.0f;
	Header(R, Y0 + 17.0f);     // the close button on the picture's corner
	const FWbAgeSite Ag = WbAge::Site(Ch, *S);
	// its name; working: the running mark in teal; dormant: a padlock (the node that wakes it on hover)
	{
		const FWbFont Ft = D.L.Head(18.0f);
		const float Nw = D.TextBox(X, Y, 24.0f, S->Name, Ft, D.L.Ink);
		if (Ag.bDormant)
		{
			D.Padlock(X + Nw + 18.0f, Y + 12.0f, 20.0f);
			H.Tip(TEXT("works_locked"), FWbRect(X + Nw + 6.0f, Y, 24.0f, 24.0f), Ag.LockName, FString(), Ag.LockPicture);
		}
		else if (S->bWorking) { BoldIcon(TEXT("running_v1"), X + Nw + 9.0f, Y + 3.0f, 18.0f, D.L.Accent); }
		Y += 24.0f + 8.0f;
	}
	// what goes in and what comes out, a minute (the small clock says the unit; no word)
	auto PerMin = [&](int32 Count) { return S->PerMinute > 0.0f ? FMath::RoundToInt(float(Count) * S->PerMinute) : S->TicksPerUnit > 0 ? FMath::RoundToInt(float(Count) * 1800.0f / S->TicksPerUnit) : 0; };
	auto Lacks = [&](int32 Good) { return S->Lacks.Contains(Good) || Ag.MissingGood == Good; };
	if (S->Takes.Num() + S->Makes.Num() > 0)
	{
		const float Ch_ = 30.0f;
		const FWbRect Rr(X, Y, Wd, Ch_ + 12.0f);
		D.Label(Rr);
		float W0 = 0.0f;
		for (const FWbGoodCount& G : S->Takes) { W0 += ChipW(G.Picture, FString::FromInt(PerMin(G.Count)), Ch_) + 4.0f; }
		if (S->Takes.Num() > 0) { W0 += 30.0f; }
		for (const FWbGoodCount& G : S->Makes) { W0 += ChipW(G.Picture, FString::FromInt(PerMin(G.Count)), Ch_) + 4.0f; }
		float Cx = X + FMath::Max(8.0f, (Wd - 26.0f - W0) * 0.5f);
		for (const FWbGoodCount& G : S->Takes) { Cx += Chip(Cx, Y + 6.0f, Ch_, G.Picture, FString::FromInt(PerMin(G.Count)), Lacks(G.Good)) + 4.0f; }
		if (S->Takes.Num() > 0) { BoldIcon(TEXT("arrow_right"), Cx + 4.0f, Y + 6.0f + (Ch_ - 18.0f) * 0.5f, 18.0f, S->bWorking ? D.L.Accent : D.L.Ink2); Cx += 30.0f; }
		for (const FWbGoodCount& G : S->Makes) { Cx += Chip(Cx, Y + 6.0f, Ch_, G.Picture, FString::FromInt(PerMin(G.Count))) + 4.0f; }
		D.Icon(TEXT("time"), Rr.R() - 22.0f, Y + 6.0f + (Ch_ - 15.0f) * 0.5f, 15.0f, D.L.Ink3);
		Hint(Rr, TEXT("works_rate"), S->Takes.Num() ? TEXT("Takes and makes, a minute") : TEXT("Makes, a minute"));
		Y += Rr.H + 10.0f;
	}
	// its piles as bars (a source's goods not yet at a station; a works' inputs waiting), then what it has made in all
	// (2b: a works' inputs in its yard, then what lies in its own pile; before the age's views: what waits)
	TArray<FWbGoodCount> Piles;
	auto Has = [](const TArray<FWbGoodCount>& In, int32 Good) { for (const FWbGoodCount& G : In) { if (G.Good == Good) { return true; } } return false; };
	for (const FWbGoodCount& G : S->Inputs) { if (S->Takes.Num() == 0 || Has(S->Takes, G.Good)) { Piles.Add(G); } }
	const int32 NIn = Piles.Num();
	// (a works' goods go straight into the stock: it has no pile of its own, its total is the line below)
	if (S->Kind != EWbSiteKind::Works) { for (const FWbGoodCount& G : S->Outputs) { if ((S->Makes.Num() == 0 || Has(S->Makes, G.Good)) && !Has(Piles, G.Good) && G.Cap > 0) { Piles.Add(G); } } }
	if (Piles.Num() == 0 && S->Inputs.Num() == 0 && S->Outputs.Num() == 0) { Piles = S->Waiting; }
	for (int32 Pi = 0; Pi < Piles.Num(); ++Pi)
	{
		const FWbGoodCount& G = Piles[Pi];
		Pile(X, Y, Wd, G, Pi < NIn && Lacks(G.Good), (int64(S->Kind) << 32) | S->Id, Pi);
		Hint(FWbRect(X, Y, Wd, 26.0f), FName(*FString::Printf(TEXT("works_pile_%d"), Pi)), TEXT("Waiting here"));
		Y += 26.0f + 6.0f;
	}
	if (S->Kind == EWbSiteKind::Works && S->Makes.Num() > 0)
	{
		const FWbRect Mr(X, Y, Wd, 26.0f);
		Pic(S->Makes[0].Picture, FWbRect(X, Y, 26.0f, 26.0f), 1.0f, true);
		BoldIcon(TEXT("check"), X + 34.0f, Y + 5.0f, 16.0f, D.L.Accent);
		D.TextBox(X + 56.0f, Y, 26.0f, FWbDraw::Num(Roll(TEXT("works_made"), S->Id, S->Made)), D.L.Number(15.0f), D.L.Ink);
		Hint(Mr, TEXT("works_made"), TEXT("Made here"));
		Y += 26.0f + 6.0f;
	}
	Y += 4.0f;
	// what it needs, as links: each input (a works), a station, a train (a source). The missing one is the ghost.
	const TArray<FWbSite>& All = Ch.Sites();
	TArray<const FWbSite*> Stations;
	for (int32 L : S->Linked) { if (All.IsValidIndex(L) && All[L].Kind == EWbSiteKind::Station) { Stations.Add(&All[L]); } }
	bool bTrain = false;
	for (const FWbSite* St : Stations) { bTrain |= Game->Core().trains_calling_at(St->Id).size() > 0; }
	if (Ag.bDormant)
	{
		// asleep: the node that wakes it, its picture and its deeds as picture, bar and numbers; a click shows it in the tree
		const FWbNode* N = nullptr;
		for (const FWbNode& Nd : Ch.Nodes()) { if (Nd.Id == Ag.LockNode) { N = &Nd; } }
		D.Leader(X, X + Wd, Y);
		Y += 10.0f;
		const int32 Nd = N ? FMath::Min(N->Deeds.Num(), 3) : 0;
		const float Bh = FMath::Max(76.0f, 26.0f + Nd * 28.0f);
		const FWbRect Br(X, Y, Wd, Bh);
		const EWbLook Ls = H.Hit(TEXT("works_node"), Br, false, true);
		if (Br.Contains(H.MouseRef)) { GWbResearchFocus = Ag.LockNode; GWbResearchFocusAt = FPlatformTime::Seconds(); }
		if (Ls == EWbLook::Hover || Ls == EWbLook::Pressed) { D.Fill(Br.Inset(-4.0f, -3.0f, -4.0f, -3.0f), RowHover(), GWbTicket ? 0.0f : D.L.RadiusWell); }
		const FWbRect Pw(X, Y + (Bh - 72.0f) * 0.5f, 72.0f, 72.0f);
		D.Label(Pw);
		Pic(N ? N->Picture : Ag.LockPicture, Pw.Inset(4.0f));
		D.Padlock(Pw.R() - 8.0f, Pw.B() - 8.0f, 16.0f);
		const float Tx = Pw.R() + 12.0f, Tw = X + Wd - Tx;
		float Ty = Y + (Bh - (22.0f + Nd * 28.0f)) * 0.5f;
		D.TextBox(Tx, Ty, 20.0f, N ? N->Name : Ag.LockName, F(600, 13.5f), D.L.Ink);
		Ty += 24.0f;
		for (int32 Di = 0; Di < Nd; ++Di)
		{
			const FWbDeed& Dd = N->Deeds[Di];
			const float Dh = 22.0f;
			Pic(Dd.Picture, FWbRect(Tx, Ty, Dh, Dh));
			const FString Nums = FString::Printf(TEXT("%s / %s"), *FWbDraw::Num(Dd.Have), *FWbDraw::Num(Dd.Need));
			const FWbFont Nf = D.L.Number(12.5f);
			const float Nw = D.TextW(Nums, Nf);
			Bar(FWbRect(Tx + Dh + 6.0f, Ty + (Dh - D.L.ProgressH) * 0.5f, Tw - Dh - 14.0f - Nw, D.L.ProgressH), Dd.Need > 0 ? float(Dd.Have) / float(Dd.Need) : 0.0f, TEXT("works_node_deed"), S->Id, Di);
			D.TextBox(X + Wd - Nw, Ty, Dh, Nums, Nf, Dd.bDone ? D.L.Accent : D.L.Ink);
			Ty += 28.0f;
		}
		Y += Bh + 8.0f;
	}
	if (!Ag.bDormant)
	{
		D.Leader(X, X + Wd, Y);
		Y += 10.0f;
		const float Ls = 48.0f;
		struct FL { FName Pic; bool bThere; FString Line; FName Click; };
		TArray<FL> Links;
		if (S->Kind == EWbSiteKind::Works)
		{
			for (const FWbGoodCount& G : S->Takes)
			{
				const bool bMissing = Lacks(G.Good) || (S->Lacks.Num() == 0 && Ag.MissingGood < 0 && S->Stall == 3);
				const FWbGood* Gd = Ch.Good(G.Good);
				Links.Add({ G.Picture, !bMissing, NoInputLine(Gd ? Gd->Id : NAME_None), NAME_None });
			}
		}
		// the station: there, it is the station itself (its name on hover, a click opens its card; a source's is the one
		// it sends to); missing, the ghost that takes the Station tool
		const FWbSite* Serving = nullptr;
		for (const FWbSite* St : Stations) { if (!Serving || St->Id == S->SendsTo) { Serving = St; } }
		Links.Add({ WbPic::Station(), Serving != nullptr, FString(TEXT("No station in reach")), FName(TEXT("link_station")) });
		const int32 StationLink = Links.Num() - 1;
		if (S->Kind == EWbSiteKind::Camp) { Links.Add({ FName(TEXT("pic_trains")), bTrain && S->Stall != 2, FString(TEXT("Full: no train takes it")), NAME_None }); }
		const float Gap = 26.0f, Tw = Links.Num() * Ls + (Links.Num() - 1) * Gap;
		float Lx = X + (Wd - Tw) * 0.5f;
		for (int32 i = 0; i < Links.Num(); ++i)
		{
			const FWbRect Lr(Lx, Y, Ls, Ls);
			if (i == StationLink && Serving)
			{
				const FName Sid(*FString::Printf(TEXT("open_station_%u"), Serving->Id));
				const EWbLook Ss = H.Hit(Sid, Lr, false, false);
				CtlBegin(Lr);
				Link(Lr, Links[i].Pic, true, NAME_None, FString());
				if (Ss == EWbLook::Hover || Ss == EWbLook::Pressed) { D.Stroke(Lr, D.L.Accent, GWbTicket ? 0.0f : D.L.RadiusWell + 1.0f, 1.5f, false); }
				CtlEnd();
				Tip(Sid, Lr, Serving->Name, FString());
			}
			else { Link(Lr, Links[i].Pic, Links[i].bThere, FName(*FString::Printf(TEXT("works_link_%d"), i)), Links[i].bThere ? FString() : Links[i].Line, Links[i].Click); }
			if (i + 1 < Links.Num()) { BoldIcon(TEXT("chevron_right"), Lx + Ls + (Gap - 14.0f) * 0.5f, Y + (Ls - 14.0f) * 0.5f, 14.0f, D.L.Ink3); }
			Lx += Ls + Gap;
		}
		Y += Ls + 10.0f;
	}
	Y += 2.0f;
}

bool FWbPanels::LiveWindow(const FWbRect& R, int32 Kind, uint32 Id)
{
	// ui-alive's live window on the thing in the world: a second camera on it, drawn over the still picture as it
	// comes in (true once it is fully there)
#if WB_UI_ALIVE
	const EWbLive What = Kind == 1 ? EWbLive::Works : Kind == 2 ? EWbLive::Station : Kind == 3 ? EWbLive::Train : Kind == 4 ? EWbLive::Town : Kind == 5 ? EWbLive::Depot : EWbLive::Camp;
	return D.LiveView(R, What, Id, NAME_None, GWbTicket ? 0.0f : D.L.Radius - 2.0f);
#else
	return false;
#endif
}

bool FWbPanels::FuelMark(uint32 Train, float Cx, float Cy, float Size, FName TipId)
{
	// a train whose fuel has run out crawls: the fuel's picture pale in a warm ring, a red "!" disc on it; the same
	// mark on its card, its row in the list and its tag in the world
	if (!WbAge::Crawls(Game, Train)) { return false; }
	const FWbAgeTrain Ag = WbAge::Train(Game, Train);
	const float Rr = Size * 0.5f;
	const FWbRect R(Cx - Rr, Cy - Rr, Size, Size);
	const float A = 0.55f + 0.45f * FMath::Sin(float(H.Now) * 4.0f);
	D.Shadow(R, FWbShadowLayer{ 0.0f, 1.0f, 3.0f, FWbCol(0.16f, 0.11f, 0.05f, 0.3f) }, Rr);
	D.Fill(R, FWbCol::Mix(D.L.CardSolid, D.L.Neg, 0.12f), Rr);
	D.Stroke(R, D.L.Neg.MulA(0.5f + 0.5f * A), Rr, 1.5f, false);
	Pic(Ag.FuelPicture.IsNone() ? FName(TEXT("good_coal")) : Ag.FuelPicture, R.Inset(Size * 0.12f), 0.9f);
	const float Sr = FMath::Max(6.0f, Size * 0.27f);
	const FWbRect Sd(R.R() - Sr * 2.0f + 3.0f, R.B() - Sr * 2.0f + 3.0f, Sr * 2.0f, Sr * 2.0f);
	D.TroubleMark(Sd.X + Sr, Sd.Y + Sr, Sr);     // n5-ticket: the shared mark
	if (!TipId.IsNone()) { Tip(TipId, R, TEXT("Out of coal: it crawls"), FString()); }
	return true;
}

void FWbPanels::TownCard(const FWbRect& R, float& Y)
{
	// a town: its picture, its name and size (hamlet, village, town, city as four small pictures: as many lit as it has
	// grown), houses and people as numbers, its growth as a bar that moves while it is served and three arrows for
	// how fast, the next house filling, what it wants and gets as pictures, the stations in it
	FWbAgeTown T;
	if (!WbAge::Town(Game, Game->PanelId, T)) { return; }
	const float X = R.X + Pad, Wd = R.W - 2 * Pad;
	const float Y0 = Y;
	Y += 12.0f;
	Y += Portrait(FWbRect(X, Y, Wd, 132.0f), T.Picture.IsNone() ? FName(TEXT("pic_town")) : T.Picture, 4, T.Id) + 10.0f;
	Header(R, Y0 + 17.0f);
	// the name; beside it its houses as a number (and its people, where the game counts them apart)
	{
		D.TextBox(X, Y, 26.0f, T.Name, D.L.Head(18.0f), D.L.Ink);
		const FWbFont Nf = D.L.Number(16.0f);
		float Rx = X + Wd;
		auto Count = [&](FName Icon, const TCHAR* Key, int64 V, const TCHAR* TipName)
		{
			const FString Nm = FWbDraw::Num(Roll(Key, T.Id, V));
			const float Nw = D.TextW(FWbDraw::Num(V), Nf);
			D.TextBox(Rx - Nw, Y, 26.0f, Nm, Nf, D.L.Ink, Nw, 1.0f);
			BoldIcon(Icon, Rx - Nw - 24.0f, Y + 4.0f, 18.0f, D.L.Ink2);
			Hint(FWbRect(Rx - Nw - 26.0f, Y, Nw + 26.0f, 26.0f), FName(Key), TipName);
			Rx -= Nw + 40.0f;
		};
		if (T.People != T.Houses) { Count(TEXT("passengers"), TEXT("town_people"), T.People, TEXT("People")); }
		Count(TEXT("home"), TEXT("town_houses"), T.Houses, TEXT("Houses"));
		Y += 26.0f + 8.0f;
	}
	// its size as a picture: hamlet, village, town, city in a row; the one it is has the teal edge, those it has
	// outgrown stay in colour, those to come are pale
	{
		const FName Pics[4] = { TEXT("town_hamlet"), TEXT("town_village"), TEXT("town_town"), TEXT("town_city") };
		const TCHAR* Names[4] = { TEXT("Hamlet"), TEXT("Village"), TEXT("Town"), TEXT("City") };
		const float Gp = 16.0f, Tw = (Wd - 3 * Gp) / 4.0f, Th = 52.0f;
		for (int32 i = 0; i < 4; ++i)
		{
			const FWbRect Tr(X + i * (Tw + Gp), Y, Tw, Th);
			const bool bNow = i == T.Size, bOn = i <= T.Size;
			if (GWbTicket)
			{
				D.Label(Tr);     // ticket: a luggage label; the present one washed and ruled in teal
				if (bNow) { D.Fill(Tr.Inset(1.0f), D.L.AccentWash); D.Stroke(Tr, D.L.Accent, 0.0f, 2.0f, false); }
			}
			else
			{
				D.Fill(Tr, bNow ? D.L.WellActive : D.L.Well, D.L.RadiusWell + 1.0f);
				if (bNow) { D.Fill(Tr, D.L.AccentWash, D.L.RadiusWell + 1.0f); D.Stroke(Tr, D.L.Accent, D.L.RadiusWell + 1.0f, 2.0f, false); }
				else { D.Stroke(Tr, D.L.Edge, D.L.RadiusWell + 1.0f); }
			}
			D.PushClip(Tr.Inset(1.0f));
			Pic(Pics[i], FWbRect(Tr.X + (Tr.W - 62.0f) * 0.5f, Tr.Y + (Tr.H - 62.0f) * 0.5f, 62.0f, 62.0f), bOn ? 1.0f : 0.55f, false, !bOn);
			D.PopClip();
			if (i < 3) { BoldIcon(TEXT("chevron_right"), Tr.R() + (Gp - 12.0f) * 0.5f, Tr.Y + (Th - 12.0f) * 0.5f, 12.0f, i < T.Size ? D.L.Accent : D.L.Ink3); }
			Hint(Tr, FName(*FString::Printf(TEXT("town_size_%d"), i)), Names[i]);
		}
		Y += Th + 10.0f;
	}
	// growth: toward the next size, and how fast (three arrows: asleep, slow, steady, fast). Served now: a light runs
	// along the bar. Under it the next house filling (a building site while one is being built).
	{
		const float Bh = 12.0f;
		const bool bTop = T.NextAt <= 0;
		const float Fr = bTop && T.Size >= 3 ? 1.0f : FMath::Clamp(T.TierProgress, 0.0f, 1.0f);
		const FString Nums = bTop ? FWbDraw::Num(T.People) : FString::Printf(TEXT("%s / %s"), *FWbDraw::Num(T.People), *FWbDraw::Num(T.NextAt));
		const FWbFont Nf = D.L.Number(13.0f);
		const float Nw = D.TextW(Nums, Nf);
		const float Pw = 3 * 9.0f + 6.0f;      // the pace arrows
		const float Bx = X + 26.0f, Bw = Wd - 26.0f - Nw - 10.0f - Pw - 6.0f;
		BoldIcon(T.People != T.Houses ? FName(TEXT("passengers")) : FName(TEXT("home")), X, Y + 3.0f, 18.0f, D.L.Ink2);
		const FWbRect Br(Bx, Y + (24.0f - Bh) * 0.5f, Bw, Bh);
		const float Shown = Ease(TEXT("town_tier"), T.Id, 0.0f, Fr, 90.0f);
		D.Fill(Br, D.L.Trough, Bh * 0.5f);
		const float Fw = FMath::Max(Bh, Br.W * Shown);
		D.Fill(FWbRect(Br.X, Br.Y, Fw, Bh), D.L.Accent, Bh * 0.5f);
		if (T.bGrowing)
		{
			// the light: a short pale band that runs along the filled part, faster as the town grows faster
			const float Ph = FMath::Fmod(float(H.Now) * (0.35f + 0.25f * T.Pace), 1.0f);
			const float Lx = Br.X + (Fw + 36.0f) * Ph - 36.0f;
			D.PushClip(FWbRect(Br.X, Br.Y, Fw, Bh));
			D.Fill(FWbRect(Lx, Br.Y, 36.0f, Bh), FWbCol(1, 1, 1, 0.4f), Bh * 0.5f);
			D.PopClip();
		}
		D.TextBox(Br.R() + 10.0f, Y, 24.0f, Nums, Nf, D.L.Ink);
		// the pace: three small arrows up, as many lit as it is fast; the lit ones lift in turn
		for (int32 i = 0; i < 3; ++i)
		{
			const bool bOn = i < T.Pace;
			const float Lift = bOn ? -2.5f * FMath::Max(0.0f, FMath::Sin(float(H.Now) * 4.0f - i * 0.9f)) : 0.0f;
			const float Ax = X + Wd - Pw + 3.0f + i * 9.0f, Ay = Y + 12.0f + Lift;
			D.Lines({ FVector2f(Ax, Ay + 3.5f), FVector2f(Ax + 4.0f, Ay - 3.5f), FVector2f(Ax + 8.0f, Ay + 3.5f) }, bOn ? D.L.Accent : D.L.Ink3.MulA(0.45f), 2.2f);
		}
		Hint(FWbRect(X, Y, Wd, 24.0f), TEXT("town_growth"), TEXT("Growth"));
		Y += 24.0f + 4.0f;
		// the next house
		Pic(TEXT("pic_site"), FWbRect(X - 3.0f, Y - 8.0f, 24.0f, 24.0f), T.Building > 0 ? 1.0f : 0.7f, true, T.Building == 0);
		Bar(FWbRect(Bx, Y + 1.0f, Bw, 6.0f), FMath::Clamp(T.Growth, 0.0f, 1.0f), TEXT("town_house"), T.Id, 0, T.bGrowing ? 1.0f : 0.6f);
		if (T.Building > 0) { D.TextBox(Bx + Bw + 10.0f, Y - 6.0f, 20.0f, FString::Printf(TEXT("+%d"), T.Building), Nf, D.L.Accent); }
		Hint(FWbRect(X, Y - 8.0f, Wd, 24.0f), TEXT("town_house"), TEXT("The next house"));
		Y += 10.0f + 12.0f;
	}
	// 3d (the notes of step 3d-demand, the card A): on a demand map the town's ask: the good and "80 / 120", one box per
	// wagon-load, what it gives (the houses, and the class's picture when the gift lifts the town to it), the research
	// deed it counts for with its progress, and the trains that bring it (a click opens one). Its goods leave the wants
	// row below (the ask is what it wants); passengers stay.
	const bool bDemand = Game->Chain().IsDemand();
	if (bDemand) { AskBlock(T, X, Wd, Y); T.Wants.RemoveAll([this](const FWbAgeWant& W) { return W.Good != Game->Chain().GoodIndex(TEXT("passengers")); }); }
	// what it wants: a slot per want (passengers, then goods). It comes: a teal tick and under it how well it is
	// supplied as a small bar; asked and not brought: the ghost with a plus; not asked yet: a padlock (its node on
	// hover)
	if (T.Wants.Num() > 0)
	{
		D.Leader(X, X + Wd, Y);
		Y += 10.0f;
		const float Ls = 52.0f, Gap = (Wd - T.Wants.Num() * Ls) / float(T.Wants.Num() + 1);
		float Lx = X + Gap;
		for (int32 i = 0; i < T.Wants.Num(); ++i)
		{
			const FWbAgeWant& Wn = T.Wants[i];
			const FWbRect Lr(Lx, Y, Ls, Ls);
			const FName Tid(*FString::Printf(TEXT("town_want_%d"), i));
			if (Wn.bLocked)
			{
				D.Label(Lr);
				Pic(Wn.Picture, Lr.Inset(4.0f), 0.6f, false, true);
				D.Padlock(Lr.R() - 9.0f, Lr.B() - 9.0f, 16.0f);
				H.Tip(Tid, Lr, Wn.LockName, FString(), Wn.LockPicture);
			}
			else
			{
				Link(Lr, Wn.Picture, Wn.bServed, Tid, Wn.bServed ? FString() : FString(TEXT("Nobody brings it")));
				Bar(FWbRect(Lr.X, Lr.B() + 6.0f, Lr.W, 5.0f), FMath::Clamp(Wn.Fed, 0.0f, 1.0f), TEXT("town_fed"), T.Id, i, Wn.bServed ? 1.0f : 0.6f);
			}
			Lx += Ls + Gap;
		}
		Y += Ls + 11.0f + 8.0f;
	}
	// its passengers, three groups: waiting at its stations; got off here in all (an arrow into the houses); left
	// from here in all (an arrow out of them)
	if (T.Stations.Num() > 0)
	{
		const FName Pp = T.Wants.Num() > 0 ? T.Wants[0].Picture : FName(TEXT("good_passengers"));
		const FWbFont Nf = D.L.Number(14.0f);
		const float Gw = Wd / 3.0f;
		// waiting
		BoldIcon(TEXT("cargo_waiting"), X, Y + 5.0f, 16.0f, D.L.Ink2);
		Chip(X + 20.0f, Y, 26.0f, Pp, FWbDraw::Num(T.PaxWaiting));
		// in
		{
			const float Gx = X + Gw + 6.0f;
			BoldIcon(TEXT("arrow_right"), Gx, Y + 4.0f, 18.0f, D.L.Accent);
			BoldIcon(TEXT("home"), Gx + 19.0f, Y + 4.0f, 18.0f, D.L.Ink);
			D.TextBox(Gx + 44.0f, Y, 26.0f, FWbDraw::Num(Roll(TEXT("town_in"), T.Id, T.PaxIn)), Nf, D.L.Ink);
		}
		// out
		{
			const float Gx = X + 2 * Gw + 6.0f;
			BoldIcon(TEXT("home"), Gx, Y + 4.0f, 18.0f, D.L.Ink);
			BoldIcon(TEXT("arrow_right"), Gx + 19.0f, Y + 4.0f, 18.0f, D.L.Ink2);
			D.TextBox(Gx + 44.0f, Y, 26.0f, FWbDraw::Num(Roll(TEXT("town_out"), T.Id, T.PaxOut)), Nf, D.L.Ink);
		}
		D.Divider(X + Gw - 4.0f, Y + 4.0f, 18.0f);
		D.Divider(X + 2 * Gw - 4.0f, Y + 4.0f, 18.0f);
		Hint(FWbRect(X, Y, Wd, 26.0f), TEXT("town_pax"), TEXT("Passengers: waiting, arrived, left"));
		Y += 26.0f + 8.0f;
	}
	// the stations in it (a click opens one), what waits on each as chips
	int32 Shown = 0;
	for (uint32 Sid : T.Stations)
	{
		const FWbSite* St = Game->Chain().Site(EWbSiteKind::Station, Sid);
		if (Shown == 0) { D.Leader(X, X + Wd, Y); Y += 6.0f; }
		const float Rh = 42.0f;
		const FString Name = Game->StationName(Sid);
		Row(FName(*FString::Printf(TEXT("open_station_%u"), Sid)), FWbRect(X - 4.0f, Y, Wd + 8.0f, Rh), false, Name);
		Pic(WbPic::Station(), FWbRect(X, Y + Rh * 0.5f - 27.0f, 54.0f, 54.0f));
		const float Nw = D.TextBox(X + 64.0f, Y, Rh, Name, F(600, 13.5f), D.L.Ink);
		float Cx = X + 64.0f + Nw + 10.0f;
		if (St) { for (const FWbGoodCount& G : St->Waiting) { if (G.Count > 0 && Cx + 60.0f < X + Wd) { Cx += Chip(Cx, Y + (Rh - 22.0f) * 0.5f, 22.0f, G.Picture, FString::FromInt(G.Count)) + 4.0f; } } }
		Y += Rh;
		if (++Shown >= 4) { break; }
	}
	if (Shown == 0)
	{
		// no station yet: the one thing to add, as the ghost
		D.Leader(X, X + Wd, Y);
		Y += 10.0f;
		Link(FWbRect(X + (Wd - 48.0f) * 0.5f, Y, 48.0f, 48.0f), WbPic::Station(), false, TEXT("town_station"), TEXT("No station in reach"), FName(TEXT("link_station")));
		Y += 48.0f + 6.0f;
	}
	Y += 2.0f;
}

void FWbPanels::List(const FWbRect& R, float& Y)
{
	const std::vector<wbg::TrainInfo> All = Game->Core().train_infos();
	TArray<const wbg::TrainInfo*> Trains;
	for (const wbg::TrainInfo& T : All) { if (T.has_engine) { Trains.Add(&T); } }
	const float X = R.X + Pad, Wd = R.W - 2 * Pad;
	Header(R, Y + 8.0f);
	Y += 10.0f;
	// a train's picture and the count
	Pic(TEXT("side_veh_tank_engine"), FWbRect(X, Y, 40.0f, 22.0f), 1.0f, true);
	D.TextBox(X + 48.0f, Y, 22.0f, FString::FromInt(Trains.Num()), FWbFont::Tight(16.0f), D.L.Ink);
	Y += 22.0f + 10.0f;
	if (Trains.Num() == 0) { return; }
	// rows of picture strips with a small state symbol; the reason on hover. As many as fit; the wheel scrolls.
	const float Rh = 42.0f;
	const int32 MaxRows = FMath::Max(4, int32((H.H - Y - 140.0f) / Rh));
	H.ListScroll = FMath::Clamp(H.ListScroll, 0, FMath::Max(0, Trains.Num() - MaxRows));
	const float Top = Y;
	for (int32 i = H.ListScroll; i < Trains.Num() && i < H.ListScroll + MaxRows; ++i)
	{
		const wbg::TrainInfo& T = *Trains[i];
		bool bWarn = false;
		const FName St = StateIcon(T, bWarn);
		const FWbRect Rr(X - 4.0f, Y, Wd + 8.0f, Rh);
		Row(FName(*FString::Printf(TEXT("open_train_%u"), T.id)), Rr, false, TrainName(T.id) + TEXT(": ") + WbT(Game->TrainStatusText(T)));
		D.TextBox(X, Y, Rh, FString::FromInt(int32(T.id)), D.L.Number(12.5f), D.L.Ink2, 20.0f, 1.0f);
		Strip(X + 28.0f, Y + 6.0f, Rh - 12.0f, SidePics(T), Wd - 62.0f);
		if (FuelMark(T.id, X + Wd - 13.0f, Y + Rh * 0.5f, 26.0f, FName(*FString::Printf(TEXT("fuel_list_%u"), T.id)))) {}
		else if (!TrainStall(T.id, X + Wd - 13.0f, Y + Rh * 0.5f, 24.0f, FName(*FString::Printf(TEXT("stall_list_%u"), T.id)))) { BoldIcon(St, X + Wd - 22.0f, Y + (Rh - 18.0f) * 0.5f, 18.0f, bWarn ? D.L.Neg : St == FName(TEXT("running_v1")) ? D.L.Accent : D.L.Ink); }
		Y += Rh;
	}
	if (Trains.Num() > MaxRows)
	{
		const float Th = MaxRows * Rh, Bh = FMath::Max(18.0f, Th * MaxRows / Trains.Num());
		const float By = Top + (Th - Bh) * H.ListScroll / FMath::Max(1, Trains.Num() - MaxRows);
		D.Fill(FWbRect(R.R() - 6.0f, Top, 2.0f, Th), D.L.Edge, 1.0f);
		D.Fill(FWbRect(R.R() - 6.0f, By, 2.0f, Bh), D.L.Ink3, 1.0f);
	}
}

void FWbPanels::Dock()
{
	if (Game->Chain().IsResearchOpen()) { Research(); return; }     // the tree covers the panel
	if (Game->Panel == EWbPanel::None) { return; }
	// on the right edge, a little above the middle, under the icon tray (as the mock-up)
	// (s3c-track-d: 26 px higher than before, the room the train card's fixed action row added above its orders, so a
	// two-stop train's card ends where it did and covers no more of the map)
	FWbRect R(H.W - DockW - D.L.Margin, FMath::Max(H.BarBottom + 8.0f, 274.0f), DockW, 0.0f);
	// 3b (M14's open point, the newcomer's finding 8): the depot's panel opens beside its depot, not at the far right of
	// a wide screen: just right of it (left of it near the right edge), where it was when it opened (it does not follow
	// the camera after)
	{
		static uint32 PlacedFor = 0; static FVector2f PlacedAt(-1.0f, -1.0f);
		// s3b-game-c (the blind tester: the train's panel always at the screen's right edge): a train's panel opens beside
		// where its engine stood when it was opened, as a depot's does beside its depot
		const bool bDepotNear = Game->Panel == EWbPanel::Depot && FWbTune::Get().F(TEXT("ui.depot_panel_near"), 1.0f) > 0.5f;
		// s3c-track-d (the newcomer: "opens at a different place each time"): a train's panel opens at the dock's one place
		const bool bTrainNear = Game->Panel == EWbPanel::Train && FWbTune::Get().F(TEXT("ui.train_panel_near"), 0.0f) > 0.5f;
		if ((bDepotNear || bTrainNear) && Game->GetRig())
		{
			const uint32 Key = Game->PanelId | (bTrainNear ? 0x80000000u : 0u);
			if (PlacedFor != Key)
			{
				PlacedFor = Key; PlacedAt = FVector2f(-1.0f, -1.0f);
				FVector2f P;
				if (bDepotNear)
				{
					const wbg::DepotView Dv = Game->Core().depot_view(Game->PanelId);
					if (Dv.id && Game->GetRig()->Project(Wb::ToUE(Dv.x + 0.5, Dv.y + 0.5, double(Game->Core().point(Dv.x, Dv.y))), P)) { PlacedAt = P / H.Scale; }
				}
				else
				{
					FVector E;
					if (Game->GetTrains() && Game->GetTrains()->EnginePos(Game->PanelId, E) && Game->GetRig()->Project(E, P)) { PlacedAt = P / H.Scale; }
				}
			}
			if (PlacedAt.X >= 0.0f)
			{
				const float Gap = 140.0f;
				float X = PlacedAt.X + Gap;
				if (X + DockW > H.W - D.L.Margin) { X = PlacedAt.X - Gap - DockW; }
				R.X = FMath::Clamp(X, D.L.Margin, H.W - DockW - D.L.Margin);
				R.Y = FMath::Clamp(PlacedAt.Y - 220.0f, H.BarBottom + 8.0f, H.H - 640.0f);
			}
		}
		else { PlacedFor = 0; }
	}
	// the card goes behind content whose height is known only once it is laid out: commands kept for it
	static float LastH = 300.0f;
	ArriveBegin(TEXT("dock"), int64(Game->Panel), Game->PanelId, FWbRect(R.X, R.Y, R.W, LastH), 4);
	const int32 At = D.Hole(10);
	float Y = R.Y;
	switch (Game->Panel)
	{
	case EWbPanel::Train: Train(R, Y); break;
	case EWbPanel::Depot: Depot(R, Y); break;
	case EWbPanel::Station: Station(R, Y); break;
	case EWbPanel::Works: WorksCard(R, Y); break;     // a source or a works
	case EWbPanel::Town: TownCard(R, Y); break;       // 2b
	default: List(R, Y); break;
	}
	const FWbRect Full(R.X, R.Y, R.W, FMath::Max(60.0f, Y - R.Y + 12.0f));
	D.FillHole(At);
	Card(Full);
	D.EndHole();
	ArriveEnd();
	LastH = Full.H;
	// step 3 round 2 (the newcomer's finding 8): the first time a depot's panel opens, a thin teal line runs from the
	// depot to its panel for a few seconds (on a wide screen the eye does not travel there by itself)
	static bool bDepotLineDone = false;
	static double DepotLineUntil = -1e9;
	static uint32 DepotLineId = 0;
	if (Game->Panel == EWbPanel::Depot && !bDepotLineDone) { bDepotLineDone = true; DepotLineUntil = H.Now + FWbTune::Get().F(TEXT("ui.depot_line_s"), 4.0f); DepotLineId = Game->PanelId; }
	if (Game->Panel == EWbPanel::Depot && Game->PanelId == DepotLineId && H.Now < DepotLineUntil && Game->GetRig())
	{
		const wbg::DepotView Dv = Game->Core().depot_view(DepotLineId);
		FVector2f P;
		if (Dv.id && Game->GetRig()->Project(Wb::ToUE(Dv.x + 0.5, Dv.y + 0.5, double(Game->Core().point(Dv.x, Dv.y))) + FVector(0, 0, 600.0), P))
		{
			P /= H.Scale;
			const float A = FMath::Clamp(float(DepotLineUntil - H.Now) / 0.8f, 0.0f, 1.0f);
			const FVector2f E(R.X - 4.0f, R.Y + 30.0f);
			D.Lines({ P, E }, D.L.Accent.WithA(0.85f * A), 2.0f);
			const FWbRect Dot(P.X - 5.0f, P.Y - 5.0f, 10.0f, 10.0f);
			D.Fill(Dot, D.L.Accent.WithA(A), 5.0f);
		}
	}
}

void FWbHud::Dock()
{
	FWbPanels P(*this);
	P.Dock();
	P.SaveScreen();     // until ui-alive calls it from Paint (then it is drawn over the title too)
}

extern float GWbResearchScroll;     // Ui/WbResearchUi.cpp

void FWbHud::Wheel(float Delta)
{
	if (FWbSaveUi::IsOpen()) { FWbSaveUi::Wheel(Delta); return; }
	if (Game->Chain().IsResearchOpen()) { GWbResearchScroll -= Delta * 120.0f; return; }
	if (Game->Panel == EWbPanel::TrainList) { ListScroll -= FMath::RoundToInt32(Delta * 3.0f); }
}

// ------------------------------------------------------------------------------------------------ in the world

void FWbHud::Signs()
{
	FWbPanels Pn(*this);
	SignRects.Reset();
	AWbCameraRig* Rig = Game->GetRig();
	if (!Rig) { SignHover = 0; return; }
	const FWbTools& T = Game->Tools();
	const bool bPick = T.GetTool() == EWbTool::Pick;
	uint32 Hover = 0;
	const std::vector<wbg::StationView> Views = Game->Core().station_views();
	// the goods chips beside a station's name fade out with the zoom (the name stays)
	const float ChipA = FWbPanels::ZoomFade(Rig);
	const bool bChipsOff = ChipA <= 0.02f;
	TMap<uint32, float> ChipWidth;
	// a map with no camp or works at all (the demo railway, a sandbox): "reaches nothing" means nothing there
	bool bAnySource = false;
	for (const FWbSite& Si : Game->Chain().Sites()) { bAnySource |= Si.Kind != EWbSiteKind::Station; }
	for (const wbg::StationView& V : Views)
	{
		FVector2f P;
		// over the middle of the station, above its building
		if (!Rig->Project(Wb::ToUE(V.sign_x, V.sign_y, V.sign_z) + FVector(0, 0, 1100.0), P)) { continue; }
		P /= Scale;
		const FString Name = UTF8_TO_TCHAR(V.name.c_str());
		// round 3: a step larger, so it reads at the first view (40 tiles)
		const FWbFont Ft = WbSignFont();
		float Cw = 0.0f;
		if (!bChipsOff)
		{
			if (const FWbSite* S = Game->Chain().Site(EWbSiteKind::Station, V.id))
			{
				for (const FWbGoodCount& G : S->Waiting) { if (G.Count > 0) { Cw += Pn.ChipW(G.Picture, FString::FromInt(G.Count), 20.0f) + 3.0f; } }
				if (S->Stall == 4 && bAnySource) { Cw += 26.0f; }     // the empty reach mark
			}
		}
		const float Tw = D.TextW(Name, Ft) + 32.0f + (Cw > 0.0f ? Cw + 4.0f : 0.0f);
		const FWbRect R(P.X - Tw * 0.5f, P.Y - 12.0f, Tw, 24.0f);
		if (R.R() < 0 || R.X > W || R.B() < BarBottom || R.Y > H) { continue; }
		// A sign under a pane (the dock, the bar) is not drawn: it showed through the dock as a faint smudge.
		if (Pn.UnderPane(R)) { continue; }     // round 3: a chip (itself a pane) does not hide a sign
		SignRects.Add({ V.id, R });
		ChipWidth.Add(V.id, Cw);
		if (R.Contains(MouseRef)) { Hover = V.id; }
	}
	SignHover = Hover;
	Pn.WorldChips();     // the camps' and works' chips, laid out clear of the signs and drawn under them
	for (const FSign& S : SignRects)
	{
		const bool bLit = S.Id == SignHover || (bPick && S.Id == T.PickStation) || (Game->Panel == EWbPanel::Station && Game->PanelId == S.Id);
		D.Shadow(S.R, FWbShadowLayer{ 0.0f, 1.0f, 4.0f, FWbCol(0.16f, 0.11f, 0.05f, 0.26f) }, 4.0f);
		// step 3 round 2 (the newcomer's finding 7): while stops are picked every station is ringed: these are what a click takes
		if (bPick) { const float Br = 0.5f + 0.5f * FMath::Sin(float(FPlatformTime::Seconds()) * 4.0f); D.Stroke(S.R.Inset(-4.0f), D.L.Accent.WithA(0.45f + 0.45f * Br), 3.0f, 2.5f, false); }
		D.Tag(S.R, bLit ? FWbCol::Hex(0xFFFDF8, 0.98f) : D.L.Card.WithA(0.95f), bLit ? D.L.Accent : D.L.Edge);     // ticket: a slip of card
		Pn.BoldIcon(FName(TEXT("station")), S.R.X + 7.0f, S.R.Y + 5.0f, 14.0f, bLit ? D.L.Accent : D.L.Ink2);
		FString Name;
		for (const wbg::StationView& V : Views) { if (V.id == S.Id) { Name = UTF8_TO_TCHAR(V.name.c_str()); } }
		const float Nw = D.TextBox(S.R.X + 25.0f, S.R.Y, S.R.H, Name, WbSignFont(), bLit ? D.L.Accent : D.L.Ink);
		const float* Cw = ChipWidth.Find(S.Id);
		if (Cw && *Cw > 0.0f)
		{
			const FWbSite* St = Game->Chain().Site(EWbSiteKind::Station, S.Id);
			float Cx = S.R.X + 25.0f + Nw + 6.0f;
			D.PushXf(FVector2f(0, 0), 1.0f, FVector2f(0, 0), ChipA);
			for (const FWbGoodCount& G : St->Waiting) { if (G.Count > 0) { Cx += Pn.Chip(Cx, S.R.Y + 2.0f, 20.0f, G.Picture, FString::FromInt(G.Count)) + 3.0f; } }
			// a station that reaches nothing: an empty reach mark
			if (St->Stall == 4 && bAnySource) { Pn.Mark(FWbPanels::MarkFor(4), Cx + 11.0f, S.R.Y + S.R.H * 0.5f, 22.0f, (uint64(EWbSiteKind::Station) << 40) | (uint64(S.Id) << 8) | 4, FName(*FString::Printf(TEXT("mark_st_%u"), S.Id))); }
			D.PopXf();
		}
	}
	// Add stop: the station under the pointer lights up on the ground too (its platform tiles outlined).
	if (bPick && (T.PickStation || T.PickDepot))
	{
		AWbLand* Land = Game->GetLand();
		auto Outline = [&](int32 Tx, int32 Ty)
		{
			if (!Land) { return; }
			int32 h[4];
			Land->DrawnCorners(Tx, Ty, h);
			FVector2f A, B, Cc, E;
			const double L = 0.12;
			if (!Rig->Project(Wb::ToUE(Tx, Ty, h[0] + L), A) || !Rig->Project(Wb::ToUE(Tx + 1, Ty, h[1] + L), B) || !Rig->Project(Wb::ToUE(Tx + 1, Ty + 1, h[3] + L), Cc) || !Rig->Project(Wb::ToUE(Tx, Ty + 1, h[2] + L), E)) { return; }
			const TArray<FVector2f> Loop = { A / Scale, B / Scale, Cc / Scale, E / Scale, A / Scale };
			D.Lines(Loop, FWbCol(0, 0, 0, 0.3f), 3.0f);
			D.Lines(Loop, FWbCol::Hex(0x4FD1C5), 1.6f);
		};
		if (T.PickStation) { for (const wbg::StationView& V : Views) { if (V.id == T.PickStation) { for (const wbg::PlatformView& Pv : V.tiles) { Outline(Pv.x, Pv.y); } } } }
		if (T.PickDepot) { const wbg::DepotView Dv = Game->Core().depot_view(T.PickDepot); Outline(Dv.x, Dv.y); }
	}
}

void FWbHud::TrainMark()
{
	if (Game->Panel != EWbPanel::Train || !Game->GetTrains() || !Game->GetRig()) { return; }
	FVector P;
	if (!Game->GetTrains()->EnginePos(Game->PanelId, P)) { return; }
	FVector2f S;
	if (!Game->GetRig()->Project(P + FVector(0, 0, 900.0), S)) { return; }
	S /= Scale;
	const FString Name = FString::Printf(TEXT("Train %u"), Game->PanelId);
	const FWbFont Ft = GWbTicket ? FWbFont::Tight(12.0f, 0.0f, 600).Caps(0.06f) : FWbFont::W(600, 11.0f);     // ticket: condensed capitals
	// 1c: a train that waits shows a small symbol beside its name; the reason on hover
	const bool bWaits = !Game->Core().wait_text(Game->PanelId).empty();
	const bool bWreck = Game->Core().train_wrecked(Game->PanelId);
	const float Tw = D.TextW(Name, Ft) + 14.0f + (bWaits ? 18.0f : 0.0f);
	FWbRect R(S.X - Tw * 0.5f, S.Y - 26.0f, Tw, 18.0f);
	// standing at a station its mark would cover the station's sign: it goes above the sign
	for (const FSign& Sg : SignRects)
	{
		if (R.X < Sg.R.R() && R.R() > Sg.R.X && R.Y < Sg.R.B() && R.B() > Sg.R.Y) { R.Y = Sg.R.Y - R.H - 6.0f; }
	}
	D.Shadow(R, FWbShadowLayer{ 0.0f, 1.0f, 4.0f, FWbCol(0, 0, 0, 0.25f) }, 4.0f);
	if (GWbTicket) { D.Ticket(R, D.L.Accent, 3.0f, D.L.Accent, 0); }     // ticket: a teal slip
	else { D.Fill(R, D.L.Accent, 4.0f); }
	D.TextBox(R.X + 7.0f, R.Y, R.H, Name, Ft, GWbTicket ? FWbCol::Hex(0xF6EFDF) : FWbCol(1, 1, 1, 1));
	if (bWaits)
	{
		D.Icon(bWreck ? FName(TEXT("broken")) : FName(TEXT("waiting")), R.R() - 19.0f, R.Y + 2.5f, 13.0f, FWbCol(1, 1, 1, 0.95f));
		Tip(FName(TEXT("train_mark")), R.Inset(-4.0f), UTF8_TO_TCHAR(Game->Core().wait_text(Game->PanelId).c_str()), FString());
	}
	// round 3: standing with wagons that fit nothing here, or waiting its turn: the mark beside the tag
	if (!FWbPanels(*this).FuelMark(Game->PanelId, R.R() + 14.0f, R.Y + R.H * 0.5f, 24.0f, TEXT("train_tag_fuel"))) { FWbPanels(*this).TrainStall(Game->PanelId, R.R() + 13.0f, R.Y + R.H * 0.5f, 22.0f, TEXT("train_tag_stall")); }
	// a small pointer down to the engine
	const TArray<FVector2f> Tip = { FVector2f(S.X - 4.0f, R.B()), FVector2f(S.X, R.B() + 5.0f), FVector2f(S.X + 4.0f, R.B()) };
	D.Lines(Tip, D.L.Accent, 2.0f);
}

void FWbPanels::AskBlock(const FWbAgeTown& T, float X, float Wd, float& Y)
{
	const FWbChain& Ch = Game->Chain();
	const FWbAsk* Ask = Ch.AskOfTown(T.Id);
	const FWbAskMet* Met = Ask ? nullptr : Ch.MetOf(T.Id);
	// round two: a town hemmed in says why in one line (with an ask open or between asks)
	const bool bHemmed = (Ask && Ask->hemmed_in) || (T.bHemmedIn && T.Stations.Num() > 0);
	if (bHemmed && !Ask && !Met)
	{
		D.Leader(X, X + Wd, Y);
		Y += 10.0f;
		Pic(TEXT("pic_site"), FWbRect(X, Y, 30.0f, 30.0f), 0.7f, true, true);
		D.TextBox(X + 38.0f, Y, 30.0f, TEXT("No land left to build on: track or a station hems it in"), D.L.Name(12.0f), D.L.Ink2, Wd - 38.0f, 0.0f);
		Y += 30.0f + 8.0f;
		return;
	}
	if (!Ask && !Met) { return; }
	const int32 Good = Ask ? int32(Ask->good) : Met->Good;
	const int32 Amount = Ask ? Ask->amount : Met->Amount, Come = Ask ? Ask->come : Met->Amount, Gift = Ask ? Ask->gift : Met->Gift;
	const FWbGood* Gd = Ch.Good(Good);
	if (!Gd || Amount <= 0) { return; }
	D.Leader(X, X + Wd, Y);
	Y += 10.0f;
	// the good and how much has come
	{
		const float Ps = 40.0f;
		Pic(Gd->Picture, FWbRect(X, Y, Ps, Ps), 1.0f, true);
		const FWbFont Nf = D.L.Number(18.0f);
		const FString Nums = FString::Printf(TEXT("%s / %s"), *FWbDraw::Num(FMath::Min(Come, Amount)), *FWbDraw::Num(Amount));
		D.TextBox(X + Ps + 8.0f, Y, Ps, Nums, Nf, D.L.Ink, Wd - Ps - 8.0f, 1.0f);
		Hint(FWbRect(X, Y, Wd, Ps), TEXT("ask_good"), Ask && Ask->invitation ? FString::Printf(TEXT("%s asks for %d %s: it has no station yet"), *T.Name, Amount, *Gd->Name.ToLower()) : FString::Printf(TEXT("%s asks for %d %s"), *T.Name, Amount, *Gd->Name.ToLower()));
		Y += Ps + 6.0f;
	}
	// one box per wagon-load, inked as loads come; met: the stamp over them
	{
		const int32 Load = FMath::Max(1, Ch.WagonLoad(Good));
		const int32 Boxes = FMath::Clamp((Amount + Load - 1) / Load, 1, 12);
		const float Gp = 4.0f, Bw = FMath::Min(30.0f, (Wd - (Boxes - 1) * Gp) / Boxes), Bh = 18.0f;
		for (int32 i = 0; i < Boxes; ++i)
		{
			const FWbRect Bx(X + i * (Bw + Gp), Y, Bw, Bh);
			const float F = FMath::Clamp(float(Come - i * Load) / float(Load), 0.0f, 1.0f);
			D.Stroke(Bx, D.L.Rule.WithA(0.55f), 0.0f, 1.0f, false);
			if (F > 0.0f) { D.Fill(FWbRect(Bx.X + 1.5f, Bx.B() - 1.5f - (Bh - 3.0f) * F, Bw - 3.0f, (Bh - 3.0f) * F), D.L.Rule.WithA(0.9f), 0.0f); }
		}
		if (Met) { D.Stamp(X + (Boxes * (Bw + Gp) - Gp) * 0.5f, Y + Bh * 0.5f, 34.0f, 0.9f); }
		Hint(FWbRect(X, Y, Wd, Bh), TEXT("ask_boxes"), FString::Printf(TEXT("One box a wagon-load (%d)"), Load));
		Y += Bh + 8.0f;
		// s3d-b (the newcomer learned only from the stock's red mark that a delivery costs): what it costs, in one line
		Pic(Gd->Picture, FWbRect(X, Y - 2.0f, 22.0f, 22.0f), 1.0f, true);
		D.TextBox(X + 28.0f, Y, 18.0f, FString::Printf(TEXT("Paid from the stock: %s %s"), *FWbDraw::Num(Amount), *Gd->Name.ToLower()), D.L.Name(12.0f), D.L.Ink2, Wd - 28.0f, 0.0f);
		Y += 24.0f;
	}
	// what it gives: the houses and "+6"; the class's picture when the gift brings the next class (its landmark)
	{
		const float Ps = 34.0f;
		Pic(TEXT("pic_hamlet"), FWbRect(X, Y, Ps, Ps), 1.0f, true);
		const FWbFont Nf = D.L.Number(16.0f);
		const FString Gt = FString::Printf(TEXT("+%d"), Gift);
		D.TextBox(X + Ps + 6.0f, Y, Ps, Gt, Nf, D.L.Ink);
		float Rx = X + Ps + 6.0f + D.TextW(Gt, Nf) + 12.0f;
		const bool bClass = T.NextAt > 0 && T.Houses + Gift >= T.NextAt && T.Size < 3;
		if (bClass)
		{
			static const FName Pics[4] = { TEXT("town_hamlet"), TEXT("town_village"), TEXT("town_town"), TEXT("town_city") };
			Pic(Pics[FMath::Clamp(T.Size + 1, 0, 3)], FWbRect(Rx, Y, Ps, Ps), 1.0f, true);
		}
		Hint(FWbRect(X, Y, Wd, Ps), TEXT("ask_gift"), bClass ? FString::Printf(TEXT("It gives %d houses, and the town grows a size"), Gift) : FString::Printf(TEXT("It gives %d houses"), Gift));
		if (Met && T.GiftLeft > 0) { D.TextBox(X + Wd - 80.0f, Y, Ps, FString::Printf(TEXT("+%d"), T.GiftLeft), D.L.Number(13.0f), D.L.Accent, 80.0f, 1.0f); }
		Y += Ps + 6.0f;
	}
	// the stall, the invitation, no land: in words (red only for the stall)
	if (bHemmed)
	{
		D.TextBox(X, Y, 18.0f, TEXT("No land left to build on: track or a station hems it in"), D.L.Name(12.0f), D.L.Ink2, Wd, 0.0f);
		Y += 20.0f;
	}
	else if (Ask && (Ask->waits || T.bWaits) && !Ask->invitation)
	{
		D.TextBox(X, Y, 18.0f, FString::Printf(TEXT("It has stopped growing: it waits for %s"), *Gd->Name.ToLower()), D.L.Name(12.0f), D.L.Stamp, Wd, 0.0f);
		Y += 20.0f;
	}
	else if (Ask && Ask->invitation)
	{
		D.TextBox(X, Y, 18.0f, TEXT("No station serves it yet"), D.L.Name(12.0f), D.L.Ink2, Wd, 0.0f);
		Y += 20.0f;
	}
	// the research deed it counts for: the selected node's "asks met", its progress
	if (const FWbNode* Sn = Ch.SelectedNode())
	{
		for (const FWbDeed& Dd : Sn->Deeds)
		{
			if (Dd.Kind != EWbDeedKind::AsksMet) { continue; }
			const float Ps = 30.0f;
			Pic(Dd.Picture, FWbRect(X, Y, Ps, Ps), 1.0f, true);
			D.TextBox(X + Ps + 8.0f, Y, Ps, FString::Printf(TEXT("%s / %s"), *FWbDraw::Num(FMath::Min(Dd.Have, Dd.Need)), *FWbDraw::Num(Dd.Need)), D.L.Number(15.0f), D.L.Ink);
			Pic(Sn->Picture, FWbRect(X + Wd - Ps, Y, Ps, Ps), 1.0f, true);
			Hint(FWbRect(X, Y, Wd, Ps), TEXT("ask_deed"), FString::Printf(TEXT("It counts for %s: asks met"), *Sn->Name));
			Y += Ps + 6.0f;
			break;
		}
	}
	// the trains that bring it: each engine's picture and its number, a click opens the train
	if (Ask && Ask->trains.Num() > 0)
	{
		const float Th = 26.0f;
		float Tx = X;
		for (uint32 Tr : Ask->trains)
		{
			const wbg::TrainInfo Ti = Game->Core().train(Tr);
			if (!Ti.id) { continue; }
			const TArray<FName> Sp = SidePics(Ti);
			const FString Nm = FString::FromInt(int32(Tr));
			const float Pw = Sp.Num() ? PicW(Sp[0], Th) : Th;
			const FWbRect Br(Tx, Y, Pw + 6.0f + D.TextW(Nm, D.L.Number(13.0f)) + 6.0f, Th);
			if (Br.R() > X + Wd) { break; }
			const FName Id(*FString::Printf(TEXT("open_train_%u"), Tr));
			const EWbLook Ls = H.Hit(Id, Br, false, false);
			if (Ls == EWbLook::Hover) { D.Fill(Br, D.L.WellHover, 3.0f); }
			if (Sp.Num()) { Pic(Sp[0], FWbRect(Tx, Y, Pw, Th), 1.0f, true); }
			D.TextBox(Tx + Pw + 6.0f, Y, Th, Nm, D.L.Number(13.0f), D.L.Ink);
			H.Tip(Id, Br, TrainName(Tr), FString());
			Tx = Br.R() + 10.0f;
		}
		Y += Th + 6.0f;
	}
	else if (Ask && !Ask->invitation)
	{
		D.TextBox(X, Y, 18.0f, FString::Printf(TEXT("No train brings %s here yet"), *Gd->Name.ToLower()), D.L.Name(12.0f), D.L.Ink2, Wd, 0.0f);
		Y += 20.0f;
	}
	Y += 4.0f;
}
