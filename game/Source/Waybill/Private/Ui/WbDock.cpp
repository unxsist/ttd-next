// The dock on the right (docs/steps/1b section 7): what the player clicked (a train, a depot, a station) or the train
// list, in one panel in a fixed place, in the light style of the top bar (art/2d/reboot/ui_top_light). Plus the name
// signs over stations, anchored to the world, and the mark over the selected train. Every text goes through the
// language table at the draw layer; every control is an action id (UWbGame::Action), so scripts can press it by name.
#include "Ui/WbHud.h"
#include "Ui/WbUiLang.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTools.h"
#include "WbTrains.h"

namespace
{
	// the light theme (as WbHud.cpp)
	const FWbCol Pane = FWbCol::Hex(0xF4F1EA, 0.93f);
	const FWbCol PaneSolid = FWbCol::Hex(0xF7F5F0, 0.98f);
	const FWbCol Text1 = FWbCol::Hex(0x22262B);
	const FWbCol Text2 = FWbCol::Hex(0x5A6068);
	const FWbCol Text3 = FWbCol::Hex(0x8A9098);
	const FWbCol LineC = FWbCol(0.0f, 0.0f, 0.0f, 0.11f);
	const FWbCol HoverC = FWbCol(0.0f, 0.0f, 0.0f, 0.055f);
	const FWbCol PressC = FWbCol(0.0f, 0.0f, 0.0f, 0.11f);
	const FWbCol Accent = FWbCol::Hex(0x1E6E6A);
	const FWbCol AccentWash = FWbCol::Hex(0x1E6E6A, 0.12f);
	const FWbCol Warn = FWbCol::Hex(0xB0450E);
	const FWbShadowLayer Shadow{ 0.0f, 2.0f, 10.0f, FWbCol(0.0f, 0.0f, 0.0f, 0.16f) };

	FWbFont F(int32 Weight, float Size) { return FWbFont::W(Weight, Size); }
	const float DockW = 304.0f, Pad = 12.0f, RowH = 22.0f;

	FName VehicleIcon(wbg::VehicleKind K)
	{
		switch (K)
		{
		// a train is listed head first, left to right, so the engine looks left, away from its wagons ("steam_l" is the
		// mirrored master, made when the icons load)
		case wbg::VehicleKind::TankEngine: case wbg::VehicleKind::TenderEngine: return TEXT("steam_l");
		case wbg::VehicleKind::Coach: return TEXT("coach");
		case wbg::VehicleKind::CoveredVan: return TEXT("wagon");     // the boxed goods wagon ("van" is a road van)
		default: return TEXT("wagon_s");                             // the open wagon
		}
	}

	FString TrainName(uint32 Id) { return FString::Printf(TEXT("Train %u"), Id); }
}

// ------------------------------------------------------------------------------------------------ pieces

float FWbHud::DockHeader(const FWbRect& R, FName Icon, const FString& Title, const FString& Sub, const FWbCol& SubInk)
{
	const float Y = R.Y;
	D.Icon(Icon, R.X + Pad, Y + 12.0f, 16.0f, Text1);
	D.TextBox(R.X + Pad + 24.0f, Y + 8.0f, 22.0f, Title, F(600, 14.0f), Text1);
	// close
	const FWbRect Cr(R.R() - 30.0f, Y + 9.0f, 20.0f, 20.0f);
	Ctls.Add({ FName(TEXT("dock_close")), Cr });
	const bool bHover = Cr.Contains(MouseRef);
	if (bHover)
	{
		D.Fill(Cr, Pressed == FName(TEXT("dock_close")) ? PressC : HoverC, 3.0f);
		if (HoverId != FName(TEXT("dock_close"))) { HoverId = TEXT("dock_close"); HoverSince = Now; }
		HoverTip = { TEXT("Close"), TEXT("Esc"), TEXT("") }; HoverRect = Cr; bHoverTip = true;
	}
	D.Icon(FName(TEXT("close")), Cr.X + 3.0f, Cr.Y + 3.0f, 14.0f, Text2);
	float Bottom = Y + 34.0f;
	if (!Sub.IsEmpty())
	{
		D.TextBox(R.X + Pad + 24.0f, Y + 30.0f, 16.0f, Sub, F(500, 11.5f), SubInk);
		Bottom = Y + 52.0f;
	}
	D.Fill(FWbRect(R.X + Pad, Bottom - 1.0f, R.W - 2 * Pad, 1.0f), LineC);
	return Bottom + 6.0f;
}

float FWbHud::DockSection(float X, float Y, float Wd, const FString& Label, const FString& Right)
{
	D.TextBox(X, Y + 4.0f, 16.0f, Label, F(600, 12.0f), Text1);
	if (!Right.IsEmpty()) { D.TextBox(X, Y + 4.0f, 16.0f, Right, F(500, 11.0f), Text2, Wd, 1.0f); }
	return Y + 24.0f;
}

bool FWbHud::DockRow(FName Id, const FWbRect& R, bool bSel, bool bMark)
{
	Ctls.Add({ Id, R });
	const bool bHover = R.Contains(MouseRef);
	if (bSel) { D.Fill(R, AccentWash, 3.0f); }
	else if (bHover) { D.Fill(R, Pressed == Id ? PressC : HoverC, 3.0f); }
	if (bMark) { D.Fill(FWbRect(R.X, R.Y + 4.0f, 2.0f, R.H - 8.0f), Accent, 1.0f); }
	return bHover;
}

TArray<float> FWbHud::DockColumns(float Wd, const TArray<TArray<FDockButton>>& Rows, bool& bOutIcons) const
{
	const float Gap = 4.0f;
	int32 N = 0;
	for (const TArray<FDockButton>& Rw : Rows) { N = FMath::Max(N, Rw.Num()); }
	TArray<float> Col;
	Col.Init(0.0f, N);
	for (const TArray<FDockButton>& Rw : Rows) { for (int32 i = 0; i < Rw.Num(); ++i) { Col[i] = FMath::Max(Col[i], D.TextW(Rw[i].Get<2>(), F(600, 11.0f)) + 14.0f); } }
	float Sum = 0.0f;
	for (float V : Col) { Sum += V; }
	const float Room = Wd - Gap * (N - 1);
	bOutIcons = Sum + 17.0f * N <= Room;
	const float Extra = (Room - Sum - (bOutIcons ? 17.0f * N : 0.0f)) / FMath::Max(N, 1);
	for (float& V : Col) { V = Extra >= 0.0f ? V + (bOutIcons ? 17.0f : 0.0f) + Extra : Room * V / FMath::Max(Sum, 1.0f); }
	return Col;
}

void FWbHud::DockButtons(float X, float& Y, float Wd, const TArray<FDockButton>& Bs, const TArray<float>* Cols, bool bColIcons)
{
	// one row of small equal buttons: id, icon, label, on, tooltip (title, key, text); an empty id is greyed out
	const float Gap = 4.0f, Bh = 24.0f;
	// each button as wide as its label needs (Dutch runs longer), the room left shared out evenly; icons for all
	// buttons of the row or for none
	const int32 N = FMath::Max(1, Bs.Num());
	TArray<float> Need;
	float Sum = 0.0f;
	for (int32 i = 0; i < Bs.Num(); ++i) { Need.Add(D.TextW(Bs[i].Get<2>(), F(600, 11.0f)) + 14.0f); Sum += Need.Last(); }
	const float Room = Wd - Gap * (N - 1);
	float MaxNeed = 0.0f;
	for (float V : Need) { MaxNeed = FMath::Max(MaxNeed, V); }
	const bool bIcons = Cols ? bColIcons : MaxNeed + 17.0f <= Room / N || (Sum + 17.0f * N <= Room && MaxNeed > Room / N);
	// equal buttons when every label fits an equal share (rows line up), else sized by their labels
	const bool bEqual = MaxNeed + (bIcons ? 17.0f : 0.0f) <= Room / N;
	const float Extra = (Room - Sum - (bIcons ? 17.0f * N : 0.0f)) / N;
	float Bx = X;
	for (int32 i = 0; i < Bs.Num(); ++i)
	{
		const FName Id = Bs[i].Get<0>();
		const FName Icon = bIcons ? Bs[i].Get<1>() : FName();
		const bool bOn = Bs[i].Get<3>();
		const float Bw = Cols && Cols->IsValidIndex(i) ? (*Cols)[i] : bEqual ? Room / N : Extra >= 0.0f ? Need[i] + (bIcons ? 17.0f : 0.0f) + Extra : Room * Need[i] / FMath::Max(Sum, 1.0f);
		const FWbRect R(Bx, Y, Bw, Bh);
		Bx += Bw + Gap;
		const bool bEnabled = !Id.IsNone() && !Id.ToString().StartsWith(TEXT("off_"));
		if (bEnabled) { Ctls.Add({ Id, R }); }
		const bool bHover = bEnabled && R.Contains(MouseRef);
		D.Fill(R, bOn ? AccentWash : bHover ? (Pressed == Id ? PressC : HoverC) : FWbCol(0, 0, 0, 0.035f), 3.0f);
		D.Stroke(R, bOn ? Accent.WithA(0.55f) : LineC, 3.0f);
		const FWbCol Ink = !bEnabled ? Text3 : bOn ? Accent : Text1;
		const FString Label = Bs[i].Get<2>();
		const FWbFont Ft = F(bOn ? 600 : 500, 11.0f);
		const float Tw = D.TextW(Label, Ft) + (Icon.IsNone() ? 0.0f : 17.0f);
		float Tx = R.X + FMath::Max(4.0f, (R.W - Tw) * 0.5f);
		if (!Icon.IsNone() && Tw + 8.0f <= R.W) { D.Icon(Icon, Tx, R.Y + 5.0f, 13.0f, Ink); Tx += 17.0f; }
		D.TextBox(Tx, R.Y, R.H, Label, Ft, Ink);
		const FTip& Tip = Bs[i].Get<4>();
		if (bHover && !Tip.Title.IsEmpty())
		{
			if (HoverId != Id) { HoverId = Id; HoverSince = Now; }
			HoverTip = Tip; HoverRect = R; bHoverTip = true;
		}
	}
	Y += Bh + 6.0f;
}

void FWbHud::VehicleStrip(float X, float Y, const std::vector<wbg::VehicleKind>& V, float MaxW)
{
	float Px = X;
	for (int32 i = 0; i < int32(V.size()); ++i)
	{
		if (Px + 14.0f > X + MaxW) { D.TextBox(Px, Y, 14.0f, FString::Printf(TEXT("+%d"), int32(V.size()) - i), F(500, 10.5f), Text3); break; }
		D.Icon(VehicleIcon(V[i]), Px, Y, 14.0f, wbg::is_engine(V[i]) ? Text1 : Text2);
		Px += 15.0f;
	}
}

// ------------------------------------------------------------------------------------------------ the panels

void FWbHud::DockTrain(const FWbRect& R, float& Y)
{
	wbg::Core& C = Game->Core();
	const wbg::TrainInfo T = C.train(Game->PanelId);
	if (!T.id) { return; }
	const bool bTrouble = T.status == wbg::TrainStatus::NoWay || T.status == wbg::TrainStatus::NoWayDepot || Game->Core().train_wrecked(T.id);     // 1c: a wreck
	Y = DockHeader(FWbRect(R.X, Y, R.W, 0), TEXT("steam"), TrainName(T.id), Game->TrainStatusText(T), bTrouble ? Warn : Text2);
	const float X = R.X + Pad, Wd = R.W - 2 * Pad;
	// the vehicles and the numbers
	VehicleStrip(X, Y + 1.0f, T.vehicles, Wd * 0.5f);
	D.TextBox(X, Y, 16.0f, FString::Printf(TEXT("%d km/h · %d kW · %d t"), T.top_speed_kmh, T.power_kw, T.weight_t), F(500, 11.0f), Text2, Wd, 1.0f);
	Y += 24.0f;
	const bool bStopped = T.stopped || T.depot != 0;
	DockButtons(X, Y, Wd, {
		MakeTuple(FName(TEXT("train_go")), FName(bStopped ? TEXT("play") : TEXT("pause")), FString(bStopped ? TEXT("Start") : TEXT("Stop")), false, FTip{ bStopped ? TEXT("Start") : TEXT("Stop"), TEXT("Enter"), TEXT("Start or stop the train where it stands.") }),
		MakeTuple(FName(T.depot ? TEXT("off_turn") : TEXT("train_turn")), FName(TEXT("rotate")), FString(TEXT("Turn")), false, FTip{ TEXT("Turn round"), TEXT(""), TEXT("The train reverses where it stands.") }),
		MakeTuple(FName(T.depot ? TEXT("off_depot") : TEXT("train_depot")), FName(TEXT("depot")), FString(TEXT("Depot")), T.status == wbg::TrainStatus::HeadingDepot, FTip{ TEXT("Send to depot"), TEXT(""), TEXT("Go to the nearest depot and stay there. Press again to cancel.") }),
		MakeTuple(FName(T.depot ? TEXT("off_follow") : TEXT("train_follow")), FName(TEXT("follow")), FString(TEXT("Follow")), Game->bFollow, FTip{ TEXT("Follow"), TEXT(""), TEXT("The camera follows the train. Moving the map stops it.") }),
		MakeTuple(FName(TEXT("train_clone")), FName(TEXT("clone")), FString(TEXT("Clone")), false, FTip{ TEXT("Clone"), TEXT(""), TEXT("A copy of this train, with a copy of its orders, in its depot.") }),
	});
	Y += 4.0f;
	// the orders
	const std::vector<wbg::Order> O = C.orders(T.id);
	Y = DockSection(X, Y, Wd, TEXT("Orders"), FString::Printf(TEXT("Stops made: %u"), T.stops));
	if (O.empty())
	{
		D.TextBox(X, Y, 18.0f, TEXT("No orders yet: press Add stop, then click stations."), F(400, 11.0f), Text3);
		Y += 22.0f;
	}
	for (int32 i = 0; i < int32(O.size()); ++i)
	{
		const FWbRect Rr(X - 4.0f, Y, Wd + 8.0f, RowH);
		const bool bCur = i == T.current_order && T.order_count > 0;
		DockRow(FName(*FString::Printf(TEXT("order_sel_%d"), i)), Rr, Game->SelOrder == i, bCur);
		D.TextBox(X + 4.0f, Y, RowH, FString::FromInt(i + 1), FWbFont::Tight(10.5f), Text3);
		const FString Name = O[i].kind == wbg::OrderKind::Depot ? FString(TEXT("Depot")) : Game->StationName(O[i].target);
		D.TextBox(X + 24.0f, Y, RowH, O[i].kind == wbg::OrderKind::Depot ? FString(TEXT("Go to the depot")) : Name, F(bCur ? 600 : 500, 11.5f), Text1);
		if (O[i].kind == wbg::OrderKind::Station && O[i].non_stop) { D.TextBox(X, Y, RowH, TEXT("non-stop"), F(500, 10.5f), Text3, Wd - 4.0f, 1.0f); }
		Y += RowH;
		if (i + 1 < int32(O.size())) { D.Fill(FWbRect(X + 20.0f, Y, Wd - 20.0f, 1.0f), LineC.MulA(0.6f)); }
	}
	Y += 6.0f;
	const bool bPicking = Game->Tools().GetTool() == EWbTool::Pick;
	const bool bSel = Game->SelOrder >= 0 && Game->SelOrder < int32(O.size());
	const bool bNonStop = bSel && O[Game->SelOrder].non_stop;
	DockButtons(X, Y, Wd, {
		MakeTuple(FName(TEXT("order_add")), FName(TEXT("plus")), FString(bSel ? TEXT("Insert stop") : TEXT("Add stop")), bPicking, FTip{ TEXT("Add stop"), TEXT("Ins"), TEXT("Then click stations or a depot on the map. With a line picked, they go before it.") }),
		MakeTuple(FName(O.empty() ? TEXT("off_skip") : TEXT("order_skip")), FName(TEXT("next_hop")), FString(TEXT("Skip")), false, FTip{ TEXT("Skip"), TEXT(""), TEXT("Go on to the next order now.") }),
		MakeTuple(FName(bSel && O[Game->SelOrder].kind == wbg::OrderKind::Station ? TEXT("order_nonstop") : TEXT("off_nonstop")), FName(), FString(TEXT("Non-stop")), bNonStop, FTip{ TEXT("Non-stop"), TEXT(""), TEXT("On the way there, the train does not stop at other stations.") }),
		MakeTuple(FName(O.empty() ? TEXT("off_del") : TEXT("order_del")), FName(TEXT("trash")), FString(TEXT("Delete")), false, FTip{ TEXT("Delete order"), TEXT("Del"), TEXT("Deletes the picked line, or the last one.") }),
	});
	if (bPicking) { D.TextBox(X, Y - 2.0f, 16.0f, TEXT("Click stations or a depot on the map. Esc ends."), F(500, 11.0f), Accent); Y += 18.0f; }
}

void FWbHud::DockDepot(const FWbRect& R, float& Y)
{
	wbg::Core& C = Game->Core();
	const wbg::DepotView Dv = C.depot_view(Game->PanelId);
	if (!Dv.id) { return; }
	const std::vector<uint32> In = C.trains_in_depot(Dv.id);
	Y = DockHeader(FWbRect(R.X, Y, R.W, 0), TEXT("depot"), FString::Printf(TEXT("Depot %u"), Dv.id),
		In.empty() ? FString(TEXT("Empty")) : In.size() == 1 ? FString(TEXT("1 train inside")) : FString::Printf(TEXT("%d trains inside"), int32(In.size())), Text2);
	const float X = R.X + Pad, Wd = R.W - 2 * Pad;
	Y = DockSection(X, Y, Wd, TEXT("Inside"));
	if (In.empty()) { D.TextBox(X, Y, 18.0f, TEXT("No trains inside. Buy one with New vehicle."), F(400, 11.0f), Text3); Y += 22.0f; }
	uint32 Sel = 0;
	for (uint32 Id : In) { if (Id == Game->DepotSel) { Sel = Id; } }
	for (uint32 Id : In)
	{
		const wbg::TrainInfo T = C.train(Id);
		const FWbRect Rr(X - 4.0f, Y, Wd + 8.0f, RowH + 2.0f);
		DockRow(FName(*FString::Printf(TEXT("depot_sel_%u"), Id)), Rr, Id == Sel, false);
		D.TextBox(X + 4.0f, Y, Rr.H, T.has_engine ? TrainName(Id) : FString(TEXT("Wagons")), F(600, 11.5f), Text1);
		VehicleStrip(X + 70.0f, Y + 4.0f, T.vehicles, Wd - 150.0f);
		D.TextBox(X, Y, Rr.H, !T.has_engine ? FString(TEXT("no engine")) : T.stopped ? FString(TEXT("Stopped")) : FString(TEXT("Leaving")), F(500, 10.5f), Text3, Wd - 4.0f, 1.0f);
		Y += Rr.H;
	}
	Y += 6.0f;
	const bool bHave = Sel != 0;
	const wbg::TrainInfo S = bHave ? C.train(Sel) : wbg::TrainInfo();
	// two rows of three that line up in columns, however long the labels run (Dutch)
	const TArray<FDockButton> Row1 = {
		MakeTuple(FName(TEXT("depot_new")), FName(TEXT("plus")), FString(TEXT("New vehicle")), Game->bBuyList, FTip{ TEXT("New vehicle"), TEXT(""), TEXT("Buy an engine (a new train) or a wagon (it joins the last train here).") }),
		MakeTuple(FName(bHave && S.has_engine ? TEXT("depot_go") : TEXT("off_go")), FName(TEXT("play")), FString(TEXT("Start")), false, FTip{ TEXT("Start"), TEXT(""), TEXT("The picked train drives out.") }),
		MakeTuple(FName(bHave && S.has_engine ? TEXT("depot_open") : TEXT("off_open")), FName(TEXT("steam")), FString(TEXT("Orders")), false, FTip{ TEXT("Open the train"), TEXT(""), TEXT("Its panel: orders, start and stop.") }),
	};
	const TArray<FDockButton> Row2 = {
		MakeTuple(FName(bHave ? TEXT("depot_sell") : TEXT("off_sell")), FName(TEXT("trash")), FString(TEXT("Sell")), false, FTip{ TEXT("Sell"), TEXT(""), TEXT("Sells the picked train.") }),
		MakeTuple(FName(bHave && S.vehicles.size() > 1 ? TEXT("depot_sell_last") : TEXT("off_sell_last")), FName(TEXT("minus")), FString(TEXT("Last wagon")), false, FTip{ TEXT("Sell the last wagon"), TEXT(""), TEXT("") }),
		MakeTuple(FName(bHave && S.has_engine ? TEXT("depot_clone") : TEXT("off_clone")), FName(TEXT("clone")), FString(TEXT("Clone")), false, FTip{ TEXT("Clone"), TEXT(""), TEXT("A copy of the picked train, with a copy of its orders.") }),
	};
	bool bColIcons = false;
	const TArray<float> Cols = DockColumns(Wd, { Row1, Row2 }, bColIcons);
	DockButtons(X, Y, Wd, Row1, &Cols, bColIcons);
	DockButtons(X, Y, Wd, Row2, &Cols, bColIcons);
	if (!Game->bBuyList) { return; }
	Y += 2.0f;
	Y = DockSection(X, Y, Wd, TEXT("New vehicle"));
	for (const wbg::VehicleModel& M : wbg::Core::vehicle_models())
	{
		const FWbRect Rr(X - 4.0f, Y, Wd + 8.0f, 34.0f);
		const FName Id(*FString::Printf(TEXT("buy_%d"), int32(M.kind)));
		if (DockRow(Id, Rr, false, false))
		{
			if (HoverId != Id) { HoverId = Id; HoverSince = Now; }
			HoverTip = { TEXT("Buy"), TEXT(""), M.engine ? TEXT("An engine starts a new train in this depot.") : TEXT("A wagon joins the last train in the depot.") };
			HoverRect = Rr; bHoverTip = true;
		}
		D.Icon(VehicleIcon(M.kind), X + 2.0f, Y + 9.0f, 16.0f, Text1);
		D.TextBox(X + 26.0f, Y + 2.0f, 16.0f, UTF8_TO_TCHAR(M.name.c_str()), F(600, 11.5f), Text1);
		const FString Facts = M.engine ? FString::Printf(TEXT("%d km/h · %d kW · %d t"), M.top_speed_kmh, M.power_kw, M.weight_t) : FString::Printf(TEXT("%d t"), M.weight_t);
		D.TextBox(X + 26.0f, Y + 17.0f, 14.0f, Facts, F(400, 10.5f), Text2);
		D.TextBox(X, Y + 2.0f, 16.0f, FWbTools::Money(M.price), F(600, 11.5f), Text1, Wd - 4.0f, 1.0f);
		Y += 34.0f;
	}
}

void FWbHud::DockStation(const FWbRect& R, float& Y)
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
	const FString Sub = FString::Printf(TEXT("%d %s · %d %s"), Rows.Num(), Rows.Num() == 1 ? TEXT("track") : TEXT("tracks"), Tiles, Tiles == 1 ? TEXT("platform tile") : TEXT("platform tiles"));
	const float X = R.X + Pad, Wd = R.W - 2 * Pad;
	if (Game->bRenaming)
	{
		Y = DockHeader(FWbRect(R.X, Y, R.W, 0), TEXT("station"), TEXT(""), Sub, Text2);
		// the name being typed, in a well over the title's place
		const FWbRect Wr(R.X + Pad + 20.0f, Y - 58.0f + 6.0f, R.W - 2 * Pad - 56.0f, 22.0f);
		D.Fill(Wr, FWbCol(1, 1, 1, 0.9f), 3.0f);
		D.Stroke(Wr, Accent, 3.0f);
		const float Tw = D.TextBox(Wr.X + 6.0f, Wr.Y, Wr.H, Game->RenameText, F(600, 13.0f), Text1);
		if (FMath::Fmod(Now, 1.0) < 0.6) { D.Fill(FWbRect(Wr.X + 7.0f + Tw, Wr.Y + 4.0f, 1.0f, Wr.H - 8.0f), Text1); }
		DockButtons(X, Y, Wd, {
			MakeTuple(FName(TEXT("rename_ok")), FName(TEXT("check")), FString(TEXT("Save")), false, FTip{ TEXT("Save the name"), TEXT("Enter"), TEXT("") }),
			MakeTuple(FName(TEXT("rename_cancel")), FName(TEXT("close")), FString(TEXT("Cancel")), false, FTip{ TEXT("Cancel"), TEXT("Esc"), TEXT("") }),
		});
	}
	else
	{
		Y = DockHeader(FWbRect(R.X, Y, R.W, 0), TEXT("station"), Game->StationName(Id), Sub, Text2);
		DockButtons(X, Y, Wd * 0.5f, {
			MakeTuple(FName(TEXT("station_rename")), FName(TEXT("edit")), FString(TEXT("Rename")), false, FTip{ TEXT("Rename"), TEXT(""), TEXT("Type a new name for the station.") }),
		});
	}
	Y += 2.0f;
	const std::vector<uint32> Calling = C.trains_calling_at(Id);
	Y = DockSection(X, Y, Wd, TEXT("Trains calling here"));
	if (Calling.empty()) { D.TextBox(X, Y, 18.0f, TEXT("No train has an order for this station yet."), F(400, 11.0f), Text3); Y += 22.0f; }
	for (uint32 Tid : Calling)
	{
		const wbg::TrainInfo T = C.train(Tid);
		const FWbRect Rr(X - 4.0f, Y, Wd + 8.0f, RowH);
		DockRow(FName(*FString::Printf(TEXT("open_train_%u"), Tid)), Rr, false, false);
		D.TextBox(X + 4.0f, Y, RowH, TrainName(Tid), F(600, 11.5f), Text1);
		D.TextBox(X + 64.0f, Y, RowH, Game->TrainStatusText(T), F(500, 11.0f), Text2);
		Y += RowH;
	}
}

void FWbHud::DockList(const FWbRect& R, float& Y)
{
	const std::vector<wbg::TrainInfo> All = Game->Core().train_infos();
	TArray<const wbg::TrainInfo*> Trains;
	for (const wbg::TrainInfo& T : All) { if (T.has_engine) { Trains.Add(&T); } }
	Y = DockHeader(FWbRect(R.X, Y, R.W, 0), TEXT("lines"), TEXT("Trains"), Trains.Num() == 1 ? FString(TEXT("1 train")) : FString::Printf(TEXT("%d trains"), Trains.Num()), Text2);
	const float X = R.X + Pad, Wd = R.W - 2 * Pad;
	if (Trains.Num() == 0) { D.TextBox(X, Y, 18.0f, TEXT("No trains yet: build a depot and buy one there."), F(400, 11.0f), Text3); Y += 22.0f; return; }
	// As many rows as the screen has room for; the wheel scrolls the rest (a slim bar shows where you are).
	const int32 MaxRows = FMath::Max(4, int32((H - Y - 60.0f) / RowH));
	ListScroll = FMath::Clamp(ListScroll, 0, FMath::Max(0, Trains.Num() - MaxRows));
	const float Top = Y;
	for (int32 i = ListScroll; i < Trains.Num() && i < ListScroll + MaxRows; ++i)
	{
		const wbg::TrainInfo& T = *Trains[i];
		const FWbRect Rr(X - 4.0f, Y, Wd + 8.0f, RowH);
		const bool bTrouble = T.status == wbg::TrainStatus::NoWay || T.status == wbg::TrainStatus::NoWayDepot || Game->Core().train_wrecked(T.id);     // 1c: a wreck
		DockRow(FName(*FString::Printf(TEXT("open_train_%u"), T.id)), Rr, false, false);
		D.TextBox(X + 4.0f, Y, RowH, TrainName(T.id), F(600, 11.5f), Text1);
		D.TextBox(X + 64.0f, Y, RowH, Game->TrainStatusText(T), F(500, 11.0f), bTrouble ? Warn : Text2);
		Y += RowH;
	}
	if (Trains.Num() > MaxRows)
	{
		const float Th = MaxRows * RowH, Bh = FMath::Max(18.0f, Th * MaxRows / Trains.Num());
		const float By = Top + (Th - Bh) * ListScroll / FMath::Max(1, Trains.Num() - MaxRows);
		D.Fill(FWbRect(R.R() - 5.0f, Top, 2.0f, Th), LineC, 1.0f);
		D.Fill(FWbRect(R.R() - 5.0f, By, 2.0f, Bh), Text3, 1.0f);
	}
}

void FWbHud::Wheel(float Delta)
{
	if (Game->Panel == EWbPanel::TrainList) { ListScroll -= FMath::RoundToInt32(Delta * 3.0f); }
}

void FWbHud::Dock()
{
	if (Game->Panel == EWbPanel::None) { return; }
	const FWbRect R(W - DockW - 8.0f, BarBottom + 8.0f, DockW, 0.0f);
	// The pane goes behind content whose height is known only once it is laid out: two commands kept for it.
	const int32 At = D.Hole(2);
	float Y = R.Y;
	switch (Game->Panel)
	{
	case EWbPanel::Train: DockTrain(R, Y); break;
	case EWbPanel::Depot: DockDepot(R, Y); break;
	case EWbPanel::Station: DockStation(R, Y); break;
	default: DockList(R, Y); break;
	}
	const FWbRect Full(R.X, R.Y, R.W, FMath::Max(60.0f, Y - R.Y + 8.0f));
	D.FillHole(At);
	D.Shadow(Full, Shadow, 5.0f);
	D.Fill(Full, Pane, 5.0f);
	D.EndHole();
	Panes.Add(Full);
}

// ------------------------------------------------------------------------------------------------ in the world

void FWbHud::Signs()
{
	SignRects.Reset();
	AWbCameraRig* Rig = Game->GetRig();
	if (!Rig) { SignHover = 0; return; }
	const FWbTools& T = Game->Tools();
	const bool bPick = T.GetTool() == EWbTool::Pick;
	uint32 Hover = 0;
	const std::vector<wbg::StationView> Views = Game->Core().station_views();
	for (const wbg::StationView& V : Views)
	{
		FVector2f P;
		// over the middle of the station, above its building
		if (!Rig->Project(Wb::ToUE(V.sign_x, V.sign_y, V.sign_z) + FVector(0, 0, 1100.0), P)) { continue; }
		P /= Scale;
		const FString Name = UTF8_TO_TCHAR(V.name.c_str());
		const FWbFont Ft = F(600, 11.5f);
		const float Tw = D.TextW(Name, Ft) + 30.0f;
		const FWbRect R(P.X - Tw * 0.5f, P.Y - 10.0f, Tw, 20.0f);
		if (R.R() < 0 || R.X > W || R.B() < BarBottom || R.Y > H) { continue; }
		// A sign under a pane (the dock, the bar) is not drawn: it showed through the dock as a faint smudge.
		bool bUnder = false;
		for (const FWbRect& Pn : PrevPanes) { if (R.X < Pn.R() && R.R() > Pn.X && R.Y < Pn.B() && R.B() > Pn.Y) { bUnder = true; break; } }
		if (bUnder) { continue; }
		SignRects.Add({ V.id, R });
		if (R.Contains(MouseRef)) { Hover = V.id; }
	}
	SignHover = Hover;
	for (const FSign& S : SignRects)
	{
		const bool bLit = S.Id == SignHover || (bPick && S.Id == T.PickStation) || (Game->Panel == EWbPanel::Station && Game->PanelId == S.Id);
		D.Shadow(S.R, FWbShadowLayer{ 0.0f, 1.0f, 4.0f, FWbCol(0, 0, 0, 0.22f) }, 3.0f);
		D.Fill(S.R, bLit ? FWbCol::Hex(0xFFFFFF, 0.97f) : PaneSolid.WithA(0.9f), 3.0f);
		if (bLit) { D.Stroke(S.R, Accent, 3.0f, 1.0f); }
		D.Icon(FName(TEXT("station")), S.R.X + 6.0f, S.R.Y + 3.5f, 13.0f, bLit ? Accent : Text2);
		FString Name;
		for (const wbg::StationView& V : Views) { if (V.id == S.Id) { Name = UTF8_TO_TCHAR(V.name.c_str()); } }
		D.TextBox(S.R.X + 22.0f, S.R.Y, S.R.H, Name, F(600, 11.5f), bLit ? Accent : Text1);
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
	const FString Name = TrainName(Game->PanelId);
	const FWbFont Ft = F(600, 11.0f);
	const float Tw = D.TextW(Name, Ft) + 14.0f;
	const FWbRect R(S.X - Tw * 0.5f, S.Y - 26.0f, Tw, 18.0f);
	D.Shadow(R, FWbShadowLayer{ 0.0f, 1.0f, 4.0f, FWbCol(0, 0, 0, 0.25f) }, 3.0f);
	D.Fill(R, Accent, 3.0f);
	D.TextBox(R.X, R.Y, R.H, Name, Ft, FWbCol(1, 1, 1, 1), R.W, 0.5f);
	// 1c: a train that waits says why, over its name ("Waiting for Train 4 to clear the junction")
	const FString Why = UTF8_TO_TCHAR(Game->Core().wait_text(Game->PanelId).c_str());
	if (!Why.IsEmpty())
	{
		const FWbFont Fw = F(500, 11.0f);
		const float Ww = D.TextW(Why, Fw) + 30.0f;
		const FWbRect Rw(S.X - Ww * 0.5f, R.Y - 23.0f, Ww, 19.0f);
		D.Shadow(Rw, FWbShadowLayer{ 0.0f, 1.0f, 4.0f, FWbCol(0, 0, 0, 0.22f) }, 3.0f);
		D.Fill(Rw, PaneSolid, 3.0f);
		D.Icon(FName(TEXT("waiting")), Rw.X + 7.0f, Rw.Y + 3.0f, 13.0f, Game->Core().train_wrecked(Game->PanelId) ? Warn : Text2);
		D.TextBox(Rw.X + 24.0f, Rw.Y, Rw.H, Why, Fw, Text1);
	}
	// a small pointer down to the engine
	const TArray<FVector2f> Tip = { FVector2f(S.X - 4.0f, R.B()), FVector2f(S.X, R.B() + 5.0f), FVector2f(S.X + 4.0f, R.B()) };
	D.Lines(Tip, Accent, 2.0f);
}
