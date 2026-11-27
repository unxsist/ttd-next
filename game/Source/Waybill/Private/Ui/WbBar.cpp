// Step 2a: the bar at the bottom centre (art/2d/ui2/look_light/ui2_light.png, the notes of step 2a-first-chain section 3).
// One row of picture buttons without labels (track, station, depot, signals, bridge, tunnel, works, trains, land,
// research, remove), a divider, undo and redo, pause, play, fast. A tool with kinds opens a tray of larger picture
// tiles above its button (signal kinds and Suggest, works, raise and lower). Locked things are pale with a padlock and
// open the research screen when clicked; hovering a button shows its name and key, nothing more. The button the
// selected node's next deed needs breathes a soft teal glow (show, don't tell).
#include "Ui/WbHud.h"
#include "Ui/WbUiLang.h"
#include "WbChain.h"
#include "WbGame.h"
#include "WbTools.h"

namespace
{
	struct FBarButton
	{
		const TCHAR* Id;
		const TCHAR* Picture;     // the game's own model (art-icons)
		const TCHAR* Fallback;    // the icon set's symbol while the atlas lacks the picture
		const TCHAR* Name;
		const TCHAR* Key;
	};

	// The order of the mock-up.
	const FBarButton GBar[] = {
		{ TEXT("tool_track"), TEXT("pic_track"), TEXT("track"), TEXT("Track"), TEXT("T") },
		{ TEXT("tool_station"), TEXT("pic_station"), TEXT("station"), TEXT("Station"), TEXT("P") },
		{ TEXT("tool_depot"), TEXT("pic_depot"), TEXT("depot"), TEXT("Depot"), TEXT("O") },
		{ TEXT("tool_signal"), TEXT("pic_signal"), TEXT("signals"), TEXT("Signals"), TEXT("I") },
		{ TEXT("tool_bridge"), TEXT("pic_bridge"), TEXT("bridge"), TEXT("Bridge"), TEXT("B") },
		{ TEXT("tool_tunnel"), TEXT("pic_tunnel"), TEXT("tunnel"), TEXT("Tunnel"), TEXT("N") },
		{ TEXT("tool_works"), TEXT("pic_works"), TEXT("industry"), TEXT("Works"), TEXT("K") },
		{ TEXT("trains"), TEXT("pic_trains"), TEXT("steam"), TEXT("Trains"), TEXT("L") },
		{ TEXT("group_land"), TEXT("pic_land"), TEXT("raise_land"), TEXT("Land"), TEXT("R") },
		{ TEXT("research_open"), TEXT("pic_research"), TEXT("diagram"), TEXT("Research"), TEXT("H") },
		{ TEXT("tool_remove"), TEXT("pic_remove"), TEXT("close"), TEXT("Remove"), TEXT("X") },
	};

	/** 0..1, breathing slowly: the pulse on the button the next deed needs. */
	float Breath(double Now) { return 0.35f + 0.65f * (0.5f + 0.5f * FMath::Sin(float(Now) * 2.0f * PI / 1.7f)); }
}

EWbLook FWbHud::Hit(FName Id, const FWbRect& R, bool bActive, bool bLocked)
{
	Ctls.Add({ Id, R, bLocked });
	const bool bHover = R.Contains(MouseRef);
	D.Touch(FWbDraw::ControlKey(Id, R), R, bHover && !bActive, bHover && Pressed == Id, bLocked);     // ui-alive: it lifts under the pointer and dips when pressed (the tool in hand stays down)
	if (bLocked) { return EWbLook::Locked; }
	if (bHover && Pressed == Id) { return EWbLook::Pressed; }
	if (bActive) { return EWbLook::Active; }
	return bHover ? EWbLook::Hover : EWbLook::Normal;
}

void FWbHud::Tip(FName Id, const FWbRect& R, const FString& Name, const FString& Key, FName LockPicture)
{
	if (!R.Contains(MouseRef) || Name.IsEmpty()) { return; }
	if (HoverId != Id) { HoverId = Id; HoverSince = Now; }
	HoverTip = FTip{ Name, Key, FString() };
	HoverTip.Picture = LockPicture;
	HoverRect = R;
	bHoverTip = true;
	bHoverAbove = true;
}

bool FWbHud::BarActive(const FString& Id) const
{
	FWbTools& T = Game->Tools();
	const EWbTool Tool = T.GetTool();
	const bool bRem = T.IsRemove();
	if (Id == TEXT("tool_track")) { return Tool == EWbTool::Track && !bRem; }
	if (Id == TEXT("tool_station")) { return Tool == EWbTool::Station; }
	if (Id == TEXT("tool_depot")) { return Tool == EWbTool::Depot; }
	if (Id == TEXT("tool_signal")) { return Tool == EWbTool::Signal; }
	if (Id == TEXT("tool_bridge")) { return Tool == EWbTool::Bridge; }
	if (Id == TEXT("tool_tunnel")) { return Tool == EWbTool::Tunnel; }
	if (Id == TEXT("tool_works")) { return Tool == EWbTool::Works; }
	if (Id == TEXT("trains")) { return Game->Panel == EWbPanel::TrainList || Tool == EWbTool::Train; }
	if (Id == TEXT("group_land")) { return Tool == EWbTool::Raise || Tool == EWbTool::Lower; }
	if (Id == TEXT("research_open")) { return Game->Chain().IsResearchOpen(); }
	if (Id == TEXT("tool_remove")) { return bRem; }
	return false;
}

void FWbHud::Bar()
{
	const FWbLook& L = D.L;
	FWbChain& Ch = Game->Chain();
	const int32 Nb = UE_ARRAY_COUNT(GBar);
	const float Bw = L.BarBtn, Bh = L.BarBtn - 4.0f, Gap = L.BarGap, Pad = L.BarPad, Sp = L.BarSpeed;
	const int32 Ns = 5;     // undo, redo | pause, play, fast
	const float SpeedW = 14.0f + Ns * Sp + (Ns - 1) * 4.0f + 14.0f + 2.0f;     // two dividers
	const float Total = Pad + Nb * Bw + (Nb - 1) * Gap + SpeedW + Pad;
	const float Height = Bh + 2.0f * Pad;
	const FWbRect R(FMath::RoundToFloat((W - Total) * 0.5f), FMath::RoundToFloat(H - L.BarBottom - Height), Total, Height);
	BarRect = R;
	TrayTop = R.Y;
	// ui-alive: the tray is drawn first, so it folds out from behind the bar (its buttons' places are known beforehand)
	BarButtons.Reset();
	for (int32 i = 0; i < Nb; ++i) { BarButtons.Add(FName(GBar[i].Id), FWbRect(R.X + Pad + i * (Bw + Gap), R.Y + Pad, Bw, Bh)); }
	BarTray();
	D.Card(R);
	Panes.Add(R);

	// The pulse: the button the next deed needs (a tray tile's id pulses its bar button while the tray is shut).
	FString PulseId = GuidePulse.IsNone() ? FString() : GuidePulse.ToString();     // round 2: the first chain's guide (WbTray.cpp)
	if (PulseId.StartsWith(TEXT("works_kind_"))) { PulseId = TEXT("tool_works"); }
	if (PulseId == TEXT("tool_raise") || PulseId == TEXT("tool_lower")) { PulseId = TEXT("group_land"); }
	if (PulseId == TEXT("tool_train")) { PulseId = TEXT("trains"); }
	const float Bre = Breath(Now);

	float X = R.X + Pad;
	const float Y = R.Y + Pad;
	// ui-alive: one teal line under the tool in hand, gliding from tool to tool
	D.bNoActiveLine = D.M.bOn;
	float ActiveX = -1.0f;
	for (int32 i = 0; i < Nb; ++i)
	{
		const FBarButton& B = GBar[i];
		const FWbRect Br(X, Y, Bw, Bh);
		const FName Id(B.Id);
		const FWbLock Lk = Ch.Lock(Id);
		const bool bActive = BarActive(B.Id);
		if (bActive && ActiveX < 0.0f) { ActiveX = Br.X; }
		const EWbLook S = Hit(Id, Br, bActive, Lk.bLocked);
		const float Pulse = !bActive && !Lk.bLocked && PulseId == B.Id ? Bre : 0.0f;
		// ui-alive: a button that a node just unlocked wakes: it pops once, rings spread from it, a light crosses it,
		// and it keeps a teal dot until the pointer has been on it
		const bool* WasLocked = SeenLock.Find(Id);
		if (WasLocked && *WasLocked && !Lk.bLocked && !WokeAt.Contains(Id)) { JustUnlocked.AddUnique(Id); }
		SeenLock.Add(Id, Lk.bLocked);
		const double* Woke = WokeAt.Find(Id);
		const float Wt = Woke && D.M.bOn ? float(D.M.Now - *Woke) : 1e9f;
		const bool bPop = Wt < 0.45f;
		if (bPop) { D.PushXf(FVector2f(0.0f, -5.0f * WbEase::Bump(Wt / 0.45f)), 1.0f + 0.12f * WbEase::Bump(Wt / 0.45f), FVector2f(Br.X + Br.W * 0.5f, Br.Y + Br.H * 0.5f), 1.0f); }
		D.PictureButton(Br, FName(B.Picture), S, Pulse, FName(B.Fallback));
		if (Id == TEXT("research_open") && Ch.IsAge() && !Ch.IsSandbox())
		{
			// step 3: the age being played, a small numeral slip on the research button; at the turn of an age it turns
			// over to the new numeral (6.0 s)
			static const TCHAR* Roman[] = { TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V"), TEXT("VI") };
			const FWbTurn& Tn = Ch.Turn();
			int32 Ai = Ch.Age();
			float K = 1.0f;
			if (Tn.bOn && !Tn.bSkipped && Tn.T < Tn.B.ResearchAt + 0.4f)
			{
				const float U = FMath::Clamp((Tn.T - Tn.B.ResearchAt) / 0.4f, 0.0f, 1.0f);
				Ai = U < 0.5f ? Tn.Age - 1 : Tn.Age;
				K = U > 0.0f ? FMath::Max(0.05f, FMath::Abs(1.0f - 2.0f * U)) : 1.0f;
			}
			const FWbRect Nr(Br.R() - 21.0f, Br.B() - 16.0f, 19.0f, 14.0f);
			D.PushXf(FVector2f(0.0f, 0.0f), K, FVector2f(Nr.X + Nr.W * 0.5f, Nr.Y + Nr.H * 0.5f), 1.0f);
			D.Ticket(Nr, L.CardSolid, 2.0f, L.Edge, 0);
			D.TextBox(Nr.X, Nr.Y, Nr.H, Roman[FMath::Clamp(Ai, 0, 5)], L.Number(10.0f), L.Ink, Nr.W, 0.5f);
			D.PopXf();
		}
		if (Id == TEXT("research_open") && Ch.ResearchNews() > 0 && !Ch.IsResearchOpen())
		{
			// s3c: research is announced: a small count on the research button (nodes unlocked since it was last open, one
			// waiting to be chosen); the log says what they are
			const FWbRect Cr(Br.R() - 17.0f, Br.Y - 3.0f, 18.0f, 18.0f);
			D.Fill(Cr, L.Stamp, 9.0f);
			D.TextBox(Cr.X, Cr.Y, Cr.H, FString::FromInt(FMath::Min(9, Ch.ResearchNews())), L.Number(10.5f), FWbCol(1, 1, 1, 1), Cr.W, 0.5f);
		}
		if (Pulse > 0.0f && bGuideStrong) { GuideCue(Br); }     // n5-first: plain to see while the first chain is led
		if (Wt < 0.6f) { D.Glint(Br.Inset(2.0f), Wt / 0.6f, 0.6f); }
		if (bPop) { D.PopXf(); }
		if (Wt < 0.9f)
		{
			D.Ripple(Br.X + Br.W * 0.5f, Br.Y + Br.H * 0.5f, Br.W * 0.45f, Br.W * 0.95f, Wt / 0.7f, L.Accent);
			D.Ripple(Br.X + Br.W * 0.5f, Br.Y + Br.H * 0.5f, Br.W * 0.45f, Br.W * 1.25f, (Wt - 0.15f) / 0.75f, FWbCol::Hex(0xE2A93B));
		}
		if (Woke)
		{
			if (Br.Contains(MouseRef) && Wt > 0.9f) { WokeAt.Remove(Id); }
			else { D.NewDot(Br.R() - 6.0f, Br.Y + 6.0f, 4.5f, FMath::Clamp((Wt - 0.3f) / 0.2f, 0.0f, 1.0f)); }
		}
		if (!(bTrayWasOpen && TrayAnchor == Id)) { Tip(Id, Br, B.Name, B.Key, Lk.bLocked ? Lk.NodePicture : FName()); }     // its open tray says it: no name over the tray
		else { D.Drop(WbKey(TEXT("tip"), int64(GetTypeHash(Id)))); }     // ... and the name that was there goes at once (it would fade inside the tray)
		X += Bw + Gap;
	}
	D.bNoActiveLine = false;
	if (D.M.bOn)
	{
		const uint64 Ka = WbKey(TEXT("bar_line_a")), Kx = WbKey(TEXT("bar_line_x"));
		if (ActiveX >= 0.0f)
		{
			if (BarLineAlpha <= 0.02f) { D.M.Set(Kx, ActiveX); }     // it appears where the tool is; it glides only from tool to tool
			BarLineX = ActiveX;
		}
		BarLineAlpha = D.M.To(Ka, ActiveX >= 0.0f ? 1.0f : 0.0f, 30.0f);
		const float Lx = D.M.To(Kx, BarLineX, 32.0f);
		if (BarLineAlpha > 0.0f && BarLineX >= 0.0f) { D.Fill(FWbRect(Lx + 5.0f, Y + Bh - (GWbTicket ? 4.0f : 3.0f), Bw - 10.0f, GWbTicket ? 2.0f : 3.0f), L.Accent.MulA(BarLineAlpha), GWbTicket ? 0.0f : 1.5f); }     // ticket: an ink underline
	}
	X += 14.0f - Gap;
	D.Divider(X - 7.0f, R.Y + 14.0f, R.H - 28.0f);
	// undo and redo, then the clock
	struct FSmall { const TCHAR* Id; const TCHAR* Icon; const TCHAR* Name; const TCHAR* Key; bool bOn; bool bEnabled; };
	const int32 Spd = Game->GetSpeed();
	const FSmall Sm[Ns] = {
		{ TEXT("undo"), TEXT("undo"), TEXT("Undo"), TEXT("Ctrl+Z"), false, Game->Core().can_undo() },
		{ TEXT("redo"), TEXT("redo"), TEXT("Redo"), TEXT("Ctrl+Y"), false, Game->Core().can_redo() },
		{ TEXT("speed_0"), TEXT("pause"), TEXT("Pause"), TEXT("Space"), Spd == 0, true },
		{ TEXT("speed_1"), TEXT("play"), TEXT("Normal speed"), TEXT("1"), Spd == 1, true },
		{ TEXT("speed_4"), TEXT("fast"), TEXT("Fast"), TEXT("Tab"), Spd == 4, true },
	};
	const float Sy = R.Y + (R.H - Sp) * 0.5f;
	for (int32 i = 0; i < Ns; ++i)
	{
		if (i == 2) { X += 14.0f - 4.0f; D.Divider(X - 7.0f, R.Y + 14.0f, R.H - 28.0f); }
		const FWbRect Br(X, Sy, Sp, Sp);
		const FName Id(Sm[i].Id);
		Ctls.Add({ Id, Br, false });
		const bool bHover = Br.Contains(MouseRef) && Sm[i].bEnabled;
		const EWbLook S = !Sm[i].bEnabled ? EWbLook::Locked : bHover && Pressed == Id ? EWbLook::Pressed : bHover ? EWbLook::Hover : EWbLook::Normal;
		// ui-alive: a speed chosen by its key (Space, 1, Tab) dips its button once, as a click does; the running
		// speed's teal eases in and out, with a soft teal wash behind it
		if (i >= 2 && Sm[i].bOn && ShownSpeed != Spd) { if (ShownSpeed >= 0) { D.M.Kick(FWbDraw::ClickKey(FWbDraw::ControlKey(Id, Br)), 100.0f); } ShownSpeed = Spd; }
		D.Touch(FWbDraw::ControlKey(Id, Br), Br, bHover, bHover && Pressed == Id, false);     // ui-alive: the symbol moves with its well
		D.BeginControl(Br);
		D.Well(Br, S == EWbLook::Locked ? EWbLook::Normal : S);
		// bold and dark as the mock-up's; the running speed in teal
		const float Is = FMath::RoundToFloat(Sp * 0.6f);
		const float OnT = D.M.To(WbKey(TEXT("speed_on"), i), Sm[i].bOn ? 1.0f : 0.0f, 40.0f);
		if (OnT > 0.0f) { D.Fill(Br.Inset(GWbTicket ? 2.0f : 1.0f), L.AccentWash.MulA(OnT), GWbTicket ? 0.0f : L.RadiusWell - 1.0f); }
		const FWbCol Ink = !Sm[i].bEnabled ? L.Ink3.MulA(0.7f) : FWbCol::Mix(L.Ink, L.Accent, OnT);
		D.IconBold(FName(Sm[i].Icon), Br.X + (Sp - Is) * 0.5f, Br.Y + (Sp - Is) * 0.5f, Is, Ink, 0.7f);
		D.EndControl();
		if (Sm[i].bEnabled && !Sm[i].bOn && GuideGlows.Contains(Id)) { GuideCue(Br, -1.0f, 3, false); }     // step 3 round 2: Fast during the first trip
		Tip(Id, Br, Sm[i].Name, Sm[i].Key);
		X += Sp + 4.0f;
	}
	BarToast();
}

void FWbHud::BarTray()
{
	// The tray of the tool in use: larger picture tiles above its button.
	const FWbLook& L = D.L;
	FWbTools& T = Game->Tools();
	FWbChain& Ch = Game->Chain();
	const EWbTool Tool = T.GetTool();
	struct FTile { FString Id; FName Picture; FName Fallback; FString Name; FString Key; bool bOn; FWbLock Lock; TArray<FWbChipPart> Cost; FString Number; };
	TArray<FTile> Tiles;
	FName Anchor;
	bool BridgeGlow = false;     // step 3
	if (Tool == EWbTool::Signal)
	{
		Anchor = TEXT("tool_signal");
		const bool bSug = T.bSuggest;
		const int32 K = int32(T.SignalKind);
		struct FK { int32 Kind; const TCHAR* Pic; const TCHAR* Name; };
		const FK Kinds[] = { { 4, TEXT("pic_sig_path"), TEXT("Path signal") }, { 5, TEXT("pic_sig_path_oneway"), TEXT("One-way path signal") }, { 0, TEXT("pic_sig_block"), TEXT("Block signal") },
			{ 1, TEXT("pic_sig_entry"), TEXT("Entry pre-signal") }, { 2, TEXT("pic_sig_exit"), TEXT("Exit pre-signal") }, { 3, TEXT("pic_sig_combo"), TEXT("Combo pre-signal") } };
		for (const FK& Kd : Kinds)
		{
			const FString Id = FString::Printf(TEXT("sig_kind_%d"), Kd.Kind);
			Tiles.Add({ Id, FName(Kd.Pic), TEXT("signals"), Kd.Name, FString(), !bSug && K == Kd.Kind, Ch.Lock(FName(*Id)) });
		}
		Tiles.Add({ TEXT("sig_suggest"), TEXT("pic_suggest"), TEXT("hint"), TEXT("Suggest signals"), TEXT("U"), bSug, Ch.Lock(TEXT("sig_suggest")) });
		FTile Every{ TEXT("sig_every"), NAME_None, TEXT("more"), TEXT("Spacing"), FString(), false, FWbLock() };
		Every.Number = FString::FromInt(T.SignalEvery);
		Tiles.Add(Every);
	}
	else if (Tool == EWbTool::Raise || Tool == EWbTool::Lower)
	{
		Anchor = TEXT("group_land");
		Tiles.Add({ TEXT("tool_raise"), TEXT("pic_raise"), TEXT("raise_land"), TEXT("Raise land"), TEXT("R"), Tool == EWbTool::Raise, FWbLock() });
		Tiles.Add({ TEXT("tool_lower"), TEXT("pic_lower"), TEXT("lower_land"), TEXT("Lower land"), TEXT("F"), Tool == EWbTool::Lower, FWbLock() });
	}
	else if (Tool == EWbTool::Works)
	{
		Anchor = TEXT("tool_works");
		for (const FWbWorksKind& Kd : Ch.WorksKinds())
		{
			FWbLock Lk; Lk.bLocked = Kd.bLocked; Lk.Node = Kd.LockedBy;
			for (const FWbNode& N : Ch.Nodes()) { if (N.Id == Kd.LockedBy) { Lk.NodePicture = N.Picture; } }
			Tiles.Add({ FString::Printf(TEXT("works_kind_%d"), Kd.Index), Kd.Picture, TEXT("industry"), Kd.Name, FString(), Ch.GetWorksKind() == Kd.Index, Lk });
		}
		// the works a later node brings, shown locked so the tray visibly goes on
		const FWbLock Brick = Ch.Lock(TEXT("good_bricks"));
		if (Brick.bLocked) { Tiles.Add({ TEXT("research_open"), TEXT("pic_brickworks"), TEXT("industry"), TEXT("Brickworks"), FString(), false, Brick }); }
	}
	else if (Tool == EWbTool::Bridge && Ch.Age() >= 1 && !Ch.IsSandbox())
	{
		// step 3: the bridge tool's fold-out: the girder bridge, the brick viaduct (locked until Viaducts). While a girder
		// drag runs longer than 10 tiles and the viaduct is open, its tile glows: it is cheaper there
		Anchor = TEXT("tool_bridge");
		const FWbLock Vl = Ch.Lock(TEXT("bridge_kind_1"));
		Tiles.Add({ TEXT("bridge_kind_0"), FWbUiPictures::Get().Has(TEXT("pic_bridge_girder")) ? FName(TEXT("pic_bridge_girder")) : FName(TEXT("pic_bridge")), TEXT("bridge"), TEXT("Girder bridge"), FString(), T.BridgeKind == 0, FWbLock() });
		Tiles.Add({ TEXT("bridge_kind_1"), TEXT("pic_viaduct"), TEXT("bridge"), TEXT("Brick viaduct"), FString(), T.BridgeKind == 1, Vl });
		// step 4a: the concrete viaduct, the third kind (locked until Concrete viaducts), from the third age on
		if (Ch.Age() >= 2) { Tiles.Add({ TEXT("bridge_kind_2"), FWbUiPictures::Get().Has(TEXT("pic_bridge_concrete")) ? FName(TEXT("pic_bridge_concrete")) : FName(TEXT("pic_viaduct")), TEXT("bridge"), TEXT("Concrete viaduct"), FString(), T.BridgeKind == 2, Ch.Lock(TEXT("bridge_kind_2")) }); }
		if (!Vl.bLocked && T.BridgeKind == 0 && T.IsDragging() && T.bHover && FMath::Max(FMath::Abs(T.HoverTile.X - T.DragStartTile().X), FMath::Abs(T.HoverTile.Y - T.DragStartTile().Y)) > 10) { GuideGlows.Add(TEXT("bridge_kind_1")); BridgeGlow = true; }
	}
	// ui-alive: a tray folding out or in is heard (once, as the motion starts)
	const bool bOpen = !Anchor.IsNone() && Tiles.Num() > 0 && BarButtons.Contains(Anchor);
	if (bOpen != bTrayWasOpen)
	{
		const FWbRect* Ar = BarButtons.Find(bOpen ? Anchor : TrayAnchor);
		UiSound(bOpen ? WbUiSnd::TrayOpen : WbUiSnd::TrayClose, NAME_None, 1, Ar ? Ar->X : -1.0f);
		bTrayWasOpen = bOpen;
	}
	if (bOpen) { TrayAnchor = Anchor; }
	if (Anchor.IsNone() || Tiles.Num() == 0) { return; }
	const FWbRect* Ab = BarButtons.Find(Anchor);
	if (!Ab) { return; }
	const bool bCost = false;     // no tile in this step costs anything to pick (a works costs nothing to place)
	const float Tw = L.TileW, Th = bCost ? L.TileH : L.TileW, Pad = L.TrayGap, Gap = 6.0f;     // square tiles when nothing costs
	const float Total = Pad + Tiles.Num() * Tw + (Tiles.Num() - 1) * Gap + Pad;
	const float Cx = Ab->X + Ab->W * 0.5f;
	const float X0 = FMath::Clamp(FMath::RoundToFloat(Cx - Total * 0.5f), 8.0f, W - Total - 8.0f);
	const FWbRect R(X0, BarRect.Y - L.TrayGap - (Th + 2.0f * Pad), Total, Th + 2.0f * Pad);
	// ui-alive: the tray rises out of the bar and folds back into it (another tool's tray: another card, so the two cross)
	const FWbArrive Arrive(D, WbKey(Anchor), R, EWbArrive::Rise);
	D.Card(R, -1.0f, true);
	Panes.Add(R);
	TrayTop = R.Y;
	float X = R.X + Pad;
	for (const FTile& Tl : Tiles)
	{
		const FWbRect Tr(X, R.Y + Pad, Tw, Th);
		const FName Id(*Tl.Id);
		const EWbLook S = Hit(Id, Tr, Tl.bOn, Tl.Lock.bLocked);
		if (!Tl.Number.IsEmpty())
		{
			// the drag's spacing: a number in a tile (every so many tiles), a click steps it
			D.BeginControl(Tr);
			D.Well(Tr, S);
			D.Icon(FName(TEXT("more")), Tr.X + (Tr.W - 18.0f) * 0.5f, Tr.Y + 14.0f, 18.0f, L.Ink3);
			D.TextBox(Tr.X, Tr.Y + 26.0f, Tr.H - 34.0f, Tl.Number, L.Number(28.0f), L.Ink, Tr.W, 0.5f);
			D.EndControl();
		}
		else
		{
			const float Pulse = (GuidePulse == Id || GuideTile == Id || (BridgeGlow && Id == TEXT("bridge_kind_1"))) && !Tl.bOn && !Tl.Lock.bLocked ? Breath(Now) : 0.0f;
			D.Tile(Tr, Tl.Picture, S, Tl.Cost, Pulse, Tl.Fallback);
			if (Pulse > 0.0f && bGuideStrong) { GuideCue(Tr, -1.0f, 1, false); }     // n5-first
			// raise and lower are land blocks that look alike: their symbol in a corner tells them apart
			if ((Tl.Id == TEXT("tool_raise") || Tl.Id == TEXT("tool_lower")) && FWbUiPictures::Get().Has(Tl.Picture))
			{
				const FWbRect Cr(Tr.R() - 30.0f, Tr.Y + 6.0f, 24.0f, 24.0f);
				D.Fill(Cr, L.CardSolid.WithA(0.9f), 12.0f);
				D.Stroke(Cr, L.Edge, 12.0f, 1.0f);
				D.Icon(Tl.Fallback, Cr.X + 4.0f, Cr.Y + 4.0f, 16.0f, L.Ink);
			}
		}
		Tip(Id, Tr, Tl.Name, Tl.Key, Tl.Lock.bLocked ? Tl.Lock.NodePicture : FName());
		X += Tw + Gap;
	}
}

void FWbHud::BarToast()
{
	// A short word over the bar for a moment (Undone, Saved, Sound off): the one place left for a word.
	if (ToastLeft <= 0.0f || ToastText.IsEmpty()) { return; }
	const FWbLook& L = D.L;
	const FString Text = WbT(ToastText);
	const float A = FMath::Clamp(ToastLeft / 0.3f, 0.0f, 1.0f);
	const FWbFont Ft = L.Name(13.0f);
	const float Tw = D.TextW(Text, Ft) + 28.0f;
	// ui-alive: it rises with the tray's top (eased) and arrives softly
	const float Top = D.M.To(WbKey(TEXT("toast_y")), TrayTop, 40.0f);
	const FWbRect R(FMath::RoundToFloat((W - Tw) * 0.5f), FMath::RoundToFloat(Top - 10.0f - 30.0f), Tw, 30.0f);
	D.BeginArrive(WbKey(TEXT("toast"), int64(GetTypeHash(ToastText))), R, EWbArrive::Rise);
	D.Card(R, -1.0f, true, A);
	D.TextBox(R.X, R.Y, R.H, Text, Ft, L.Ink.MulA(A), R.W, 0.5f);
	D.EndArrive();
}
