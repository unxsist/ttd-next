#include "Ui/WbHud.h"
#include "WbWarmup.h"     // first-view
#include "Ui/WbUiLang.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbSettings.h"
#include "WbTools.h"
#include "WbTune.h"

namespace
{
	// The light theme of sketch 1: warm off-white panels a little see-through, charcoal text, one deep teal accent.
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
}

bool FWbHud::Init(FString& OutError)
{
	if (!Theme.Load(OutError)) { return false; }
	Theme.SetTheme(TEXT("light"));
	WbApplyLook(Theme, D.L);     // 2a: the look of the light mock-up (tokens.json "look")
	Fonts.Init();
	if (!Icons.Load(Theme, OutError)) { return false; }
	if (!Images.Load(Theme, OutError)) { return false; }
	Glyphs.Init();
	return true;
}

float FWbHud::AutoScale(float ViewH) const
{
	// One reference pixel is 1.25 device pixels at 1440 lines, in proportion to the height, in steps of 5 %.
	return FMath::Clamp(FMath::RoundToFloat(ViewH / 1152.0f / 0.05f) * 0.05f, 0.85f, 2.5f);
}

bool FWbHud::WantsPointer(const FVector2f& DevicePx) const
{
	if (bHidden) { return false; }
	const FVector2f R = DevicePx / FMath::Max(Scale, 0.01f);
	if (Game->GetScreen() != EWbScreen::None) { return true; }     // a screen over the world takes every press
	for (const FWbRect& P : PrevPanes) { if (P.Contains(R)) { return true; } }
	return false;
}

bool FWbHud::Mouse(int32 Kind, int32 Btn, const FVector2f& DevicePx)
{
	MouseRef = DevicePx / FMath::Max(Scale, 0.01f);
	if (bHidden || Btn != 0) { return WantsPointer(DevicePx); }
	FName Under;
	for (const FCtl& C : PrevCtls) { if (C.R.Contains(MouseRef)) { Under = C.Id; } }
	if (Kind == 1)
	{
		if (!WantsPointer(DevicePx)) { return false; }
		Pressed = Under;
		return true;
	}
	if (Kind == 2)
	{
		const bool bMine = !Pressed.IsNone() || WantsPointer(DevicePx);
		if (!Pressed.IsNone() && Pressed == Under) { const FName Id = Pressed; Pressed = NAME_None; Game->Action(Id); return true; }
		Pressed = NAME_None;
		return bMine;
	}
	return false;
}

bool FWbHud::ControlAt(FName Id, FVector2f& Out) const
{
	for (const FCtl& C : PrevCtls)
	{
		if (C.Id == Id) { Out = FVector2f(C.R.X + C.R.W * 0.5f, C.R.Y + C.R.H * 0.5f) * Scale; return true; }
	}
	return false;
}

void FWbHud::Panel(const FWbRect& R, float Radius)
{
	D.Shadow(R, Shadow, Radius);
	D.Fill(R, Pane, Radius);
	Panes.Add(R);
}

bool FWbHud::Button(FName Id, const FWbRect& R, FName Icon, const FString& Label, bool bOn, bool bEnabled, const FTip& Tip, bool bLabelBelow)
{
	Ctls.Add({ Id, R });
	const bool bHover = R.Contains(MouseRef) && bEnabled;
	if (bOn) { D.Fill(R, AccentWash, 4.0f); }
	else if (bHover) { D.Fill(R, Pressed == Id ? PressC : HoverC, 4.0f); }
	const FWbCol Ink = !bEnabled ? Text3 : bOn ? Accent : Text1;
	if (bLabelBelow)
	{
		const float Is = 16.0f;
		if (!Icon.IsNone()) { D.Icon(Icon, R.X + (R.W - Is) * 0.5f, R.Y + 4.0f, Is, Ink); }
		D.TextBox(R.X, R.Y + 21.0f, 13.0f, Label, F(bOn ? 600 : 500, 10.5f), Ink, R.W, 0.5f);
		if (bOn) { D.Fill(FWbRect(R.X + 8.0f, R.B() - 2.0f, R.W - 16.0f, 2.0f), Accent, 1.0f); }
	}
	else
	{
		const float Is = 14.0f;
		float X = R.X + 8.0f;
		if (!Icon.IsNone()) { D.Icon(Icon, X, R.Y + (R.H - Is) * 0.5f, Is, Ink); X += Is + 6.0f; }
		D.TextBox(X, R.Y, R.H, Label, F(bOn ? 600 : 500, 11.5f), Ink);
	}
	if (bHover && !Tip.Title.IsEmpty())
	{
		if (HoverId != Id) { HoverId = Id; HoverSince = Now; }
		HoverTip = Tip; HoverRect = R; bHoverTip = true;
	}
	return bHover;
}

void FWbHud::Bar()
{
	const float Bh = 40.0f;
	Panel(FWbRect(0.0f, 0.0f, W, Bh));
	D.Fill(FWbRect(0.0f, Bh - 1.0f, W, 1.0f), LineC);
	FWbTools& T = Game->Tools();
	const int32 Group = T.GetTool() == EWbTool::None ? -1 : FWbTools::GroupOf(T.GetTool());
	struct FB { const TCHAR* Id; const TCHAR* Icon; const TCHAR* Label; bool bOn; bool bEnabled; FTip Tip; float Wd; };
	const int32 Sp = Game->GetSpeed();
	const TArray<TArray<FB>> Groups = {
		{
			{ TEXT("group_rail"), TEXT("track"), TEXT("Rail"), Group == 0, true, { TEXT("Rail"), TEXT(""), TEXT("Track, bridges, tunnels, remove.") }, 56.0f },
			{ TEXT("group_land"), TEXT("raise_land"), TEXT("Land"), Group == 1, true, { TEXT("Land"), TEXT(""), TEXT("Raise and lower the land.") }, 56.0f },
			{ TEXT("trains"), TEXT("steam"), TEXT("Trains"), Game->Panel == EWbPanel::TrainList, true, { TEXT("Trains"), TEXT("L"), TEXT("All trains and what they are doing.") }, 56.0f },
		},
		{
			{ TEXT("undo"), TEXT("undo"), TEXT("Undo"), false, Game->Core().can_undo(), { TEXT("Undo"), TEXT("Ctrl+Z"), TEXT("Take back the last change.") }, 50.0f },
			{ TEXT("redo"), TEXT("redo"), TEXT("Redo"), false, Game->Core().can_redo(), { TEXT("Redo"), TEXT("Ctrl+Y"), TEXT("Do it again.") }, 50.0f },
		},
		{
			{ TEXT("speed_0"), TEXT("pause"), TEXT("Pause"), Sp == 0, true, { TEXT("Pause"), TEXT("Space"), TEXT("Stop the clock. You can still build.") }, 50.0f },
			{ TEXT("speed_1"), TEXT("play"), TEXT("Normal"), Sp == 1, true, { TEXT("Normal speed"), TEXT("1"), TEXT("") }, 50.0f },
			{ TEXT("speed_4"), TEXT("fast"), TEXT("Fast"), Sp == 4, true, { TEXT("Fast"), TEXT("Tab"), TEXT("Four times as fast.") }, 50.0f },
		},
		{
			{ TEXT("newmap"), TEXT("new_map"), TEXT("New map"), false, true, { TEXT("New map"), TEXT("Ctrl+N"), TEXT("Make another map.") }, 60.0f },
			{ TEXT("settings"), TEXT("settings"), TEXT("Settings"), Game->GetScreen() == EWbScreen::Settings, true, { TEXT("Settings"), TEXT("F10"), TEXT("Graphics, language, keys.") }, 60.0f },
			{ TEXT("handbook"), TEXT("info"), TEXT("Handbook"), bBook, true, { TEXT("Handbook"), TEXT("F1"), TEXT("Short pages on building, trains and signals.") }, 60.0f },
		},
	};
	float Total = 0.0f;
	for (const TArray<FB>& G : Groups) { for (const FB& B : G) { Total += FMath::Max(B.Wd, D.TextW(WbT(B.Label), F(600, 10.5f)) + 16.0f) + 2.0f; } Total += 17.0f; }
	float X = FMath::Max(8.0f, (W - Total) * 0.5f);
	for (int32 g = 0; g < Groups.Num(); ++g)
	{
		if (g > 0) { D.Fill(FWbRect(X + 7.0f, 8.0f, 1.0f, Bh - 16.0f), LineC); X += 17.0f; }
		for (const FB& B : Groups[g])
		{
			const float Wd = FMath::Max(B.Wd, D.TextW(WbT(B.Label), F(600, 10.5f)) + 16.0f);
			Button(FName(B.Id), FWbRect(X, 2.0f, Wd, Bh - 4.0f), FName(B.Icon), B.Label, B.bOn, B.bEnabled, B.Tip, true);
			X += Wd + 2.0f;
		}
	}
	BarBottom = Bh;
}

void FWbHud::Strip()
{
	FWbTools& T = Game->Tools();
	if (T.GetTool() == EWbTool::None) { return; }
	struct FB { const TCHAR* Id; const TCHAR* Icon; const TCHAR* Label; bool bOn; FTip Tip; };
	TArray<FB> Bs;
	const EWbTool Tool = T.GetTool();
	const bool bRem = T.IsRemove();
	switch (FWbTools::GroupOf(Tool))
	{
	case 0:
		Bs = {
			{ TEXT("tool_track"), TEXT("track"), TEXT("Track"), Tool == EWbTool::Track, { TEXT("Track"), TEXT("T"), TEXT("Drag to lay track. Where you press in the tile picks the first piece.") } },
			{ TEXT("tool_station"), TEXT("station"), TEXT("Station"), Tool == EWbTool::Station, { TEXT("Station"), TEXT("P"), TEXT("Drag a rectangle of platforms. Z turns them.") } },
			{ TEXT("tool_depot"), TEXT("depot"), TEXT("Depot"), Tool == EWbTool::Depot, { TEXT("Depot"), TEXT("O"), TEXT("Click a tile; the doors face the nearest track. Z turns it.") } },
			{ TEXT("tool_signal"), TEXT("signals"), TEXT("Signals"), Tool == EWbTool::Signal, { TEXT("Signals"), TEXT("I"), TEXT("Click beside the track to place a signal; drag to place a row.") } },     // 1c
			{ TEXT("tool_bridge"), TEXT("bridge"), TEXT("Bridge"), Tool == EWbTool::Bridge, { TEXT("Bridge"), TEXT("B"), TEXT("Drag from one end to the other, along a row.") } },
			{ TEXT("tool_tunnel"), TEXT("tunnel"), TEXT("Tunnel"), Tool == EWbTool::Tunnel, { TEXT("Tunnel"), TEXT("N"), TEXT("Point at a slope; the tunnel goes into the hill.") } },
			{ TEXT("tool_remove"), TEXT("remove"), TEXT("Remove"), bRem, { TEXT("Remove"), TEXT("X"), TEXT("The same tool removes instead of builds. Ctrl+drag removes track too.") } },
		};
		if (Tool == EWbTool::Station || Tool == EWbTool::Depot)
		{
			Bs.Add({ TEXT("tool_turn"), TEXT("rotate"), TEXT("Turn"), false, { TEXT("Turn"), TEXT("Z"), Tool == EWbTool::Station ? TEXT("Platforms west to east, or south to north.") : TEXT("Turns the depot's doors to the next side.") } });
		}
		break;
	case 1:
		Bs = {
			{ TEXT("tool_raise"), TEXT("raise_land"), TEXT("Raise"), Tool == EWbTool::Raise, { TEXT("Raise land"), TEXT("R"), TEXT("Raise a corner one level; drag over an area.") } },
			{ TEXT("tool_lower"), TEXT("lower_land"), TEXT("Lower"), Tool == EWbTool::Lower, { TEXT("Lower land"), TEXT("F"), TEXT("Lower a corner one level. Land at the lowest level is water.") } },
		};
		break;
	case 3:
		return;     // Add stop: the train's panel says what to do
	default:
		Bs = {
			{ TEXT("tool_train"), TEXT("steam"), TEXT("Train"), Tool == EWbTool::Train && !bRem, { TEXT("Train"), TEXT("V"), TEXT("Click a piece of track: a tank engine and three wagons.") } },
			{ TEXT("tool_remove"), TEXT("remove"), TEXT("Remove"), bRem, { TEXT("Remove"), TEXT("X"), TEXT("Click a train to remove it.") } },
		};
		break;
	}
	const float Bh = 28.0f;
	TArray<float> Widths;
	float Total = 8.0f;
	for (const FB& B : Bs) { const float Wd = 8.0f + 14.0f + 6.0f + D.TextW(WbT(B.Label), F(600, 11.5f)) + 10.0f; Widths.Add(Wd); Total += Wd + 2.0f; }
	const FWbRect R((W - Total) * 0.5f, BarBottom + 4.0f, Total, Bh + 6.0f);
	Panel(R, 5.0f);
	float X = R.X + 4.0f;
	for (int32 i = 0; i < Bs.Num(); ++i)
	{
		Button(FName(Bs[i].Id), FWbRect(X, R.Y + 3.0f, Widths[i], Bh), FName(Bs[i].Icon), Bs[i].Label, Bs[i].bOn, true, Bs[i].Tip, false);
		X += Widths[i] + 2.0f;
	}
	if (Tool == EWbTool::Signal) { SignalStrip(R.B() + 4.0f); }     // 1c
}

void FWbHud::SignalStrip(float Top)
{
	// 1c: the signal tool's kind picker (path signal first), the helper, the drag's spacing
	FWbTools& T = Game->Tools();
	struct FB { FString Id; FName Icon; FString Label; bool bOn; FTip Tip; };
	const bool bSug = T.bSuggest;
	const int32 K = int32(T.SignalKind);
	const TArray<FB> Bs = {
		{ TEXT("sig_kind_4"), FName(), TEXT("Path"), !bSug && K == 4, { TEXT("Path signal"), TEXT(""), TEXT("The one to use: lets a train through when its own way is free.") } },
		{ TEXT("sig_kind_5"), TEXT("one_way"), TEXT("One-way path"), !bSug && K == 5, { TEXT("One-way path signal"), TEXT(""), TEXT("A path signal trains can never pass from behind. For double lines.") } },
		{ TEXT("sig_kind_0"), FName(), TEXT("Block"), !bSug && K == 0, { TEXT("Block signal"), TEXT(""), TEXT("Red while a train is in the block behind it.") } },
		{ TEXT("sig_kind_1"), FName(), TEXT("Entry"), !bSug && K == 1, { TEXT("Entry pre-signal"), TEXT(""), TEXT("Green only when an exit signal behind it is green.") } },
		{ TEXT("sig_kind_2"), FName(), TEXT("Exit"), !bSug && K == 2, { TEXT("Exit pre-signal"), TEXT(""), TEXT("At a platform's end: tells the entry signal whether this way out is free.") } },
		{ TEXT("sig_kind_3"), FName(), TEXT("Combo"), !bSug && K == 3, { TEXT("Combo pre-signal"), TEXT(""), TEXT("An entry and an exit signal in one.") } },
		{ TEXT("sig_suggest"), TEXT("hint"), TEXT("Suggest"), bSug, { TEXT("Suggest signals"), TEXT("U"), TEXT("Point at a junction: the helper shows what to place and why. Click places them.") } },
		{ TEXT("sig_every"), FName(), FString::Printf(TEXT("Every %d tiles"), T.SignalEvery), false, { TEXT("Spacing"), TEXT(""), TEXT("A drag places a signal every so many tiles. Click to change.") } },
		{ TEXT("handbook_signals"), TEXT("info"), TEXT("Which signal?"), false, { TEXT("Which signal do I use?"), TEXT("F1"), TEXT("The handbook's page on signals.") } },
	};
	const float Bh = 26.0f;
	TArray<float> Widths;
	float Total = 8.0f + 14.0f;
	for (const FB& B : Bs) { const float Wd = 8.0f + (B.Icon.IsNone() ? 0.0f : 20.0f) + D.TextW(WbT(B.Label), F(600, 11.5f)) + 10.0f; Widths.Add(Wd); Total += Wd + 2.0f; }
	const FWbRect R((W - Total) * 0.5f, Top, Total, Bh + 6.0f);
	Panel(R, 5.0f);
	float X = R.X + 4.0f;
	for (int32 i = 0; i < Bs.Num(); ++i)
	{
		if (i == 6 || i == 7) { D.Fill(FWbRect(X + 4.0f, R.Y + 7.0f, 1.0f, R.H - 14.0f), LineC); X += 9.0f; }
		Button(FName(*Bs[i].Id), FWbRect(X, R.Y + 3.0f, Widths[i], Bh), Bs[i].Icon, Bs[i].Label, Bs[i].bOn, true, Bs[i].Tip, false);
		X += Widths[i] + 2.0f;
	}
}

void FWbHud::Tooltip()
{
	if (!bHoverTip || Now - HoverSince < 0.35) { return; }
	const FString Title = WbT(HoverTip.Title);
	const FString Body = HoverTip.Text.IsEmpty() ? FString() : WbT(HoverTip.Text);
	const FWbFont Ft = F(600, 12.0f), Fb = F(400, 11.5f), Fk = FWbFont::Tight(10.5f);
	const float KeyW = HoverTip.Key.IsEmpty() ? 0.0f : D.TextW(HoverTip.Key, Fk) + 10.0f;
	const float Tw = FMath::Max(D.TextW(Title, Ft) + (KeyW > 0 ? KeyW + 10.0f : 0.0f), Body.IsEmpty() ? 0.0f : D.TextW(Body, Fb)) + 20.0f;
	const float Th = Body.IsEmpty() ? 28.0f : 46.0f;
	const float X = FMath::Clamp(HoverRect.X + HoverRect.W * 0.5f - Tw * 0.5f, 6.0f, W - Tw - 6.0f);
	const float Y = HoverRect.B() + 8.0f;
	const FWbRect R(X, Y, Tw, Th);
	D.Shadow(R, Shadow, 4.0f);
	D.Fill(R, PaneSolid, 4.0f);
	D.Stroke(R, LineC, 4.0f);
	D.TextBox(X + 10.0f, Y + 6.0f, 16.0f, Title, Ft, Text1);
	if (KeyW > 0.0f)
	{
		const FWbRect K(X + Tw - 10.0f - KeyW, Y + 6.0f, KeyW, 16.0f);
		D.Fill(K, FWbCol(0, 0, 0, 0.07f), 3.0f);
		D.Stroke(K, LineC, 3.0f);
		D.TextBox(K.X, K.Y, K.H, HoverTip.Key, Fk, Text2, K.W, 0.5f);
	}
	if (!Body.IsEmpty()) { D.TextBox(X + 10.0f, Y + 24.0f, 16.0f, Body, Fb, Text2); }
}

void FWbHud::Pointer()
{
	FWbTools& T = Game->Tools();
	AWbCameraRig* Rig = Game->GetRig();
	AWbLand* Land = Game->GetLand();
	if (!Rig || !Land || !T.bHover) { return; }
	if (T.GetTool() == EWbTool::None) { return; }     // no tool, no selector: the map is left alone while he only looks
	// The tile under the pointer, outlined on its drawn corners; for raise and lower its corner, marked.
	auto Proj = [&](double X, double Y, double Lv, FVector2f& Out) { FVector2f P; if (!Rig->Project(Wb::ToUE(X, Y, Lv), P)) { return false; } Out = P / Scale; return true; };
	const bool bLand = T.GetTool() == EWbTool::Raise || T.GetTool() == EWbTool::Lower;
	const FWbCol Ink = T.bHasPreview && !T.bPreviewOk ? FWbCol::Hex(0xE0402A, 0.95f) : FWbCol(1.0f, 1.0f, 1.0f, 0.92f);
	auto Outline = [&](int32 Tx, int32 Ty)
	{
		if (Tx < 0 || Ty < 0 || Tx >= Land->MapW() || Ty >= Land->MapH()) { return; }
		int32 h[4];
		Land->DrawnCorners(Tx, Ty, h);
		const double Lift = 0.02;
		FVector2f A, B, C, E;
		if (!Proj(Tx, Ty, FMath::Max<double>(h[0], AWbLand::WaterLevel()) + Lift, A) || !Proj(Tx + 1, Ty, FMath::Max<double>(h[1], AWbLand::WaterLevel()) + Lift, B)
			|| !Proj(Tx + 1, Ty + 1, FMath::Max<double>(h[3], AWbLand::WaterLevel()) + Lift, C) || !Proj(Tx, Ty + 1, FMath::Max<double>(h[2], AWbLand::WaterLevel()) + Lift, E)) { return; }
		const TArray<FVector2f> Loop = { A, B, C, E, A };
		D.Lines(Loop, FWbCol(0.0f, 0.0f, 0.0f, 0.35f), 2.6f);
		D.Lines(Loop, Ink, 1.3f);
	};
	if (bLand)
	{
		const FIntPoint P = T.HoverPoint;
		for (int32 dy = -1; dy <= 0; ++dy) { for (int32 dx = -1; dx <= 0; ++dx) { Outline(P.X + dx, P.Y + dy); } }
		FVector2f C;
		if (Proj(P.X, P.Y, Game->Core().point(P.X, P.Y) + 0.02, C))
		{
			D.Fill(FWbRect(C.X - 4.0f, C.Y - 4.0f, 8.0f, 8.0f), FWbCol(0, 0, 0, 0.4f), 1.0f);
			D.Fill(FWbRect(C.X - 3.0f, C.Y - 3.0f, 6.0f, 6.0f), Ink, 1.0f);
		}
	}
	else { Outline(T.HoverTile.X, T.HoverTile.Y); }

	// The tag at the pointer: length and price.
	if (!T.Tag.IsEmpty())
	{
		const FString Tag = WbT(T.Tag);
		const FWbFont Ft = F(600, 11.5f);
		const float Tw = D.TextW(Tag, Ft) + 16.0f;
		const FVector2f P = Game->Pointer / Scale;
		const FWbRect R(FMath::Min(P.X + 18.0f, W - Tw - 4.0f), FMath::Min(P.Y + 20.0f, H - 52.0f), Tw, 21.0f);
		D.Shadow(R, Shadow, 3.0f);
		D.Fill(R, PaneSolid, 3.0f);
		D.Stroke(R, LineC, 3.0f);
		D.TextBox(R.X, R.Y, R.H, Tag, Ft, Text1, R.W, 0.5f);
	}
}

void FWbHud::FloatTexts(float Dt)
{
	AWbCameraRig* Rig = Game->GetRig();
	for (int32 i = Floats.Num() - 1; i >= 0; --i) { Floats[i].Age += Dt; if (Floats[i].Age > 1.3f) { Floats.RemoveAt(i); } }
	if (!Rig) { return; }
	for (const FFloat& Fl : Floats)
	{
		FVector2f P;
		if (!Rig->Project(Fl.World, P)) { continue; }
		P /= Scale;
		const float T = Fl.Age / 1.3f;
		const float Rise = 46.0f * (1.0f - FMath::Pow(1.0f - T, 2.0f));
		const float A = FMath::Clamp((1.0f - T) / 0.45f, 0.0f, 1.0f) * FMath::Clamp(Fl.Age / 0.06f, 0.0f, 1.0f);
		const FWbFont Ft = F(600, 11.5f);
		const float Tw = D.TextW(Fl.Text, Ft) + 12.0f;
		const FWbRect R(P.X - Tw * 0.5f, P.Y - 34.0f - Rise, Tw, 18.0f);
		D.Fill(R, PaneSolid.MulA(0.82f * A), 3.0f);
		D.TextBox(R.X, R.Y, R.H, Fl.Text, Ft, Text1.MulA(A), R.W, 0.5f);
	}
}

void FWbHud::HintLine()
{
	FWbTools& T = Game->Tools();
	FString Text = ToastLeft > 0.0f ? WbT(ToastText) : WbT(T.Hint);
	if (Text.IsEmpty()) { return; }
	const bool bWarn = ToastLeft <= 0.0f && T.bHintIsReason;
	const FWbFont Ft = F(bWarn ? 600 : 500, 11.5f);
	const float Hh = 22.0f;
	const float Tw = D.TextW(Text, Ft) + (bWarn ? 34.0f : 20.0f);
	const FWbRect R(0.0f, H - Hh, FMath::Min(Tw, W), Hh);
	D.Fill(R, Pane);
	D.Fill(FWbRect(R.R() - 1.0f, R.Y, 1.0f, R.H), LineC);
	D.Fill(FWbRect(R.X, R.Y, R.W, 1.0f), LineC);
	float X = 10.0f;
	if (bWarn) { D.Icon(FName(TEXT("warning")), X, R.Y + 4.0f, 14.0f, Warn); X += 20.0f; }
	D.TextBox(X, R.Y, Hh, Text, Ft, bWarn ? Warn : Text1);
}

void FWbHud::Settings()
{
	D.Fill(FWbRect(0, 0, W, H), FWbCol(0.08f, 0.09f, 0.10f, 0.22f));
	Panes.Add(FWbRect(0, 0, W, H));
	FWbSettings& S = Game->Settings();
	const float Pw = 640.0f, Ph = 560.0f;
	const FWbRect R((W - Pw) * 0.5f, FMath::Max(56.0f, (H - Ph) * 0.5f), Pw, Ph);
	D.Shadow(R, FWbShadowLayer{ 0.0f, 8.0f, 30.0f, FWbCol(0, 0, 0, 0.28f) }, 6.0f);
	D.Fill(R, PaneSolid, 6.0f);
	D.TextBox(R.X + 20.0f, R.Y + 14.0f, 22.0f, TEXT("Settings"), F(700, 15.0f), Text1);
	{
		const FWbRect Cr(R.R() - 84.0f, R.Y + 12.0f, 72.0f, 26.0f);
		Ctls.Add({ FName(TEXT("set_close")), Cr });
		D.Fill(Cr, Cr.Contains(MouseRef) ? HoverC : FWbCol(0, 0, 0, 0.04f), 4.0f);
		D.TextBox(Cr.X, Cr.Y, Cr.H, TEXT("Close"), F(600, 11.5f), Text1, Cr.W, 0.5f);
	}
	float Y = R.Y + 52.0f;
	auto Row = [&](const TCHAR* Label, const TArray<TPair<FString, FString>>& Options, int32 Chosen)
	{
		D.TextBox(R.X + 20.0f, Y, 28.0f, Label, F(500, 12.0f), Text2);
		float X = R.X + 190.0f;
		for (int32 i = 0; i < Options.Num(); ++i)
		{
			const float Wd = D.TextW(WbT(Options[i].Value), F(600, 11.5f)) + 22.0f;
			const FWbRect Br(X, Y + 1.0f, Wd, 26.0f);
			Ctls.Add({ FName(*Options[i].Key), Br });
			const bool bOn = i == Chosen;
			D.Fill(Br, bOn ? AccentWash : Br.Contains(MouseRef) ? HoverC : FWbCol(0, 0, 0, 0.035f), 4.0f);
			if (bOn) { D.Stroke(Br, Accent, 4.0f, 1.0f); }
			D.TextBox(Br.X, Br.Y, Br.H, Options[i].Value, F(bOn ? 600 : 500, 11.5f), bOn ? Accent : Text1, Br.W, 0.5f);
			X += Wd + 4.0f;
		}
		Y += 34.0f;
	};
	Row(TEXT("Graphics"), { { TEXT("set_preset_0"), TEXT("Low") }, { TEXT("set_preset_1"), TEXT("Medium") }, { TEXT("set_preset_2"), TEXT("High") }, { TEXT("set_preset_3"), TEXT("Top") } }, S.Preset);
	Row(TEXT("Language"), { { TEXT("set_lang_en"), TEXT("English") }, { TEXT("set_lang_nl"), TEXT("Nederlands") } }, WbLanguage() == TEXT("nl") ? 1 : 0);
	Row(TEXT("90-degree turns"), { { TEXT("set_90_on"), TEXT("Allowed") }, { TEXT("set_90_off"), TEXT("Not allowed") } }, S.bAllow90 ? 0 : 1);
	// land adjusts (docs/rules/13-land-adjusts.md)
	Row(TEXT("Land under track"), { { TEXT("set_adjust_on"), TEXT("Shapes itself") }, { TEXT("set_adjust_off"), TEXT("Stays (foundations)") } }, S.bAdjustLand ? 0 : 1);
	Row(TEXT("Interface size"), { { TEXT("set_scale_90"), TEXT("90 %") }, { TEXT("set_scale_100"), TEXT("100 %") }, { TEXT("set_scale_115"), TEXT("115 %") }, { TEXT("set_scale_130"), TEXT("130 %") } },
		S.UiScalePct <= 95 ? 0 : S.UiScalePct <= 107 ? 1 : S.UiScalePct <= 122 ? 2 : 3);
	Row(TEXT("Sound"), { { TEXT("set_vol_0"), TEXT("Off") }, { TEXT("set_vol_25"), TEXT("25 %") }, { TEXT("set_vol_50"), TEXT("50 %") }, { TEXT("set_vol_80"), TEXT("80 %") }, { TEXT("set_vol_100"), TEXT("100 %") } }, S.bMuted || S.VolumePct <= 12 ? 0 : S.VolumePct <= 37 ? 1 : S.VolumePct <= 65 ? 2 : S.VolumePct <= 90 ? 3 : 4);
	Y += 6.0f;
	D.Fill(FWbRect(R.X + 20.0f, Y, Pw - 40.0f, 1.0f), LineC);
	Y += 10.0f;
	D.TextBox(R.X + 20.0f, Y, 20.0f, TEXT("Keys"), F(600, 12.0f), Text1);
	Y += 24.0f;
	const TPair<const TCHAR*, const TCHAR*> Keys[] = {
		{ TEXT("Track"), TEXT("T") }, { TEXT("Station"), TEXT("P") }, { TEXT("Depot"), TEXT("O") }, { TEXT("Turn station or depot"), TEXT("Z") },
		{ TEXT("Bridge"), TEXT("B") }, { TEXT("Tunnel"), TEXT("N") }, { TEXT("Remove"), TEXT("X") }, { TEXT("Raise land"), TEXT("R") },
		{ TEXT("Lower land"), TEXT("F") }, { TEXT("Signals"), TEXT("I") }, { TEXT("Suggest signals"), TEXT("U") }, { TEXT("Handbook"), TEXT("F1") }, { TEXT("Trains"), TEXT("L") }, { TEXT("Add stop (train panel)"), TEXT("Ins") }, { TEXT("Start or stop the train"), TEXT("Enter") },
		{ TEXT("Delete the picked order"), TEXT("Del") }, { TEXT("Put the tool away, close the panel"), TEXT("Esc") },
		{ TEXT("Undo"), TEXT("Ctrl+Z") }, { TEXT("Redo"), TEXT("Ctrl+Y") }, { TEXT("Pause"), TEXT("Space") }, { TEXT("Fast"), TEXT("Tab") },
		{ TEXT("Move the map"), TEXT("WASD, arrows, right-drag") }, { TEXT("Zoom"), TEXT("Wheel") }, { TEXT("Turn"), TEXT("Q, E, middle-drag") }, { TEXT("Grid"), TEXT("G") },
		{ TEXT("New map"), TEXT("Ctrl+N") }, { TEXT("Note"), TEXT("F8") }, { TEXT("Sound on or off"), TEXT("M") },
	};
	const int32 N = UE_ARRAY_COUNT(Keys);
	for (int32 i = 0; i < N; ++i)
	{
		const float Cx = R.X + 20.0f + (i % 2) * (Pw - 40.0f) * 0.5f;
		const float Cy = Y + (i / 2) * 19.0f;
		D.TextBox(Cx, Cy, 18.0f, Keys[i].Key, F(400, 11.0f), Text2);
		D.TextBox(Cx, Cy, 18.0f, Keys[i].Value, FWbFont::Tight(10.5f), Text1, (Pw - 40.0f) * 0.5f - 12.0f, 1.0f);
	}
}

void FWbHud::Paint(FSlateWindowElementList& Out, int32& Layer, const FVector2f& Origin, const FVector2f& Size, float Dt)
{
	Now += Dt;
	ToastLeft = FMath::Max(0.0f, ToastLeft - Dt);
	const float NewScale = AutoScale(Size.Y) * UserScale;
	if (!FMath::IsNearlyEqual(NewScale, Scale) || Icons.NumSlots() == 0)
	{
		Scale = NewScale;
		Icons.Reset();
		Icons.Prewarm(Scale);
		if (Glyphs.IsReady()) { Glyphs.Reset(); }
	}
	W = Size.X / Scale;
	H = Size.Y / Scale;
	MouseRef = Game->Pointer / Scale;
	Icons.Update();
	Fonts.Trim(Now);
	D.Begin(Scale, &Fonts, &Icons, &Glyphs);
	PrevCtls = MoveTemp(Ctls); Ctls.Reset();
	PrevPanes = MoveTemp(Panes); Panes.Reset();
	bHoverTip = false;
	const bool bLoading = Game->GetWarmup() && Game->GetWarmup()->IsBusy();     // first-view: the loading screen covers all
	if (!bHidden && !bClean && !bLoading)
	{
		const EWbScreen Scr = Game->GetScreen();
		if (Scr == EWbScreen::None) { TownLabels(); Signs(); TrainMark(); CardMarkers(); SignalTags(); FloatTexts(Dt); Pointer(); }     // CardMarkers: 1c     // TownLabels: world-game
		else { SignRects.Reset(); SignHover = 0; }
		if (Scr != EWbScreen::Menu || Game->InGame()) { Bar(); }     // first-view: the title screen has no bar
		if (Scr == EWbScreen::None) { Strip(); Dock(); BookTop = 0.0f; Handbook(); CardsDraw(); HintLine(); }     // Handbook, CardsDraw: 1c
		if (Scr == EWbScreen::Menu) { Title(); }     // first-view: Ui/WbTitle.cpp
		if (Scr == EWbScreen::Settings) { Settings(); }
		if (!bHoverTip) { HoverId = NAME_None; }
		Tooltip();
	}
	Loading();     // first-view: the loading screen and its fade (Ui/WbTitle.cpp)
	Game->PaintOverlay(D);
	D.Flush(Out, Layer, Origin);
	Glyphs.Upload();
}
