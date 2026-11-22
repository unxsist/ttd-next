#include "WbTools.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbRail.h"
#include "Ui/WbHud.h"
#include "Ui/WbUiLang.h"

namespace
{
	// Piece lines inside a tile (W, E, S, N edge middles; WE, SN, SW, SE, NW, NE).
	const FVector2D Mid[4] = { FVector2D(0.0, 0.5), FVector2D(1.0, 0.5), FVector2D(0.5, 0.0), FVector2D(0.5, 1.0) };
	const int32 From[6] = { 0, 2, 2, 2, 0, 1 };
	const int32 To[6] = { 1, 3, 0, 1, 3, 3 };

	double SegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D D = B - A;
		const double T = FMath::Clamp(FVector2D::DotProduct(P - A, D) / FMath::Max(D.SizeSquared(), 1e-9), 0.0, 1.0);
		return FVector2D::Distance(P, A + D * T);
	}
}

const TCHAR* FWbTools::Name(EWbTool T)
{
	switch (T)
	{
	case EWbTool::Track: return TEXT("track");
	case EWbTool::Bridge: return TEXT("bridge");
	case EWbTool::Tunnel: return TEXT("tunnel");
	case EWbTool::Raise: return TEXT("raise");
	case EWbTool::Lower: return TEXT("lower");
	case EWbTool::Train: return TEXT("train");
	case EWbTool::Station: return TEXT("station");
	case EWbTool::Depot: return TEXT("depot");
	case EWbTool::Pick: return TEXT("pick");
	default: return TEXT("none");
	}
}

EWbTool FWbTools::FromName(const FString& S)
{
	for (EWbTool T : { EWbTool::Track, EWbTool::Bridge, EWbTool::Tunnel, EWbTool::Raise, EWbTool::Lower, EWbTool::Train, EWbTool::Station, EWbTool::Depot, EWbTool::Pick })
	{
		if (S == Name(T)) { return T; }
	}
	return EWbTool::None;
}

void FWbTools::Turn()
{
	if (Tool == EWbTool::Station) { StationAxis ^= 1; }
	else if (Tool == EWbTool::Depot)
	{
		// W, N, E, S, round: clockwise seen from above
		static const int32 Next[4] = { 3, 2, 0, 1 };   // W->N, E->S, S->W, N->E
		DepotExit = Next[DepotExit & 3];
		bDepotExitSet = true;
	}
	bHaveLast = false;
}

void FWbTools::SetTool(EWbTool T)
{
	if (bDragging) { bDragging = false; }
	if (T != Tool) { bDepotExitSet = false; }
	Tool = T;
	PickStation = PickDepot = 0;
	if (T == EWbTool::None || T == EWbTool::Raise || T == EWbTool::Lower || T == EWbTool::Pick) { bRemove = false; }
	ClearShown();
	bHaveLast = false;
	UpdateHint();
}

void FWbTools::SetRemove(bool bOn)
{
	bRemove = bOn;
	if (bRemove && (Tool == EWbTool::None || Tool == EWbTool::Raise || Tool == EWbTool::Lower || Tool == EWbTool::Pick)) { Tool = EWbTool::Track; }
	bHaveLast = false;
	UpdateHint();
}

FString FWbTools::Money(int64 Amount)
{
	const bool bNl = WbLanguage() == TEXT("nl");
	FString Digits = FString::Printf(TEXT("%lld"), (long long)FMath::Abs(Amount));
	FString Out;
	for (int32 i = 0; i < Digits.Len(); ++i)
	{
		if (i > 0 && (Digits.Len() - i) % 3 == 0) { Out.AppendChar(bNl ? TEXT('.') : TEXT(',')); }
		Out.AppendChar(Digits[i]);
	}
	return (Amount < 0 ? TEXT("−") : TEXT("")) + FString(bNl ? TEXT("£ ") : TEXT("£")) + Out;
}

uint8 FWbTools::NearestPiece(int32 X, int32 Y, double Fx, double Fy, bool bExisting) const
{
	const uint8 Mask = bExisting ? Game->Core().tile(X, Y).pieces : 0x3F;
	double Best = 1e9;
	uint8 Out = 0xFF;
	for (uint8 p = 0; p < 6; ++p)
	{
		if (!(Mask & (1 << p))) { continue; }
		const double D = SegDist(FVector2D(Fx, Fy), Mid[From[p]], Mid[To[p]]);
		if (D < Best) { Best = D; Out = p; }
	}
	return Out;
}

bool FWbTools::SameCmd(const wbg::Cmd& A, const wbg::Cmd& B)
{
	if (A.kind != B.kind || A.x != B.x || A.y != B.y || A.x1 != B.x1 || A.y1 != B.y1 || A.piece != B.piece || A.reverse != B.reverse || A.id != B.id) { return false; }
	if (A.points.size() != B.points.size()) { return false; }
	for (size_t i = 0; i < A.points.size(); ++i) { if (A.points[i].x != B.points[i].x || A.points[i].y != B.points[i].y) { return false; } }
	return true;
}

bool FWbTools::CommandNow(wbg::Cmd& C, TArray<wbg::PieceRef>& ExtraRed) const
{
	if (Tool == EWbTool::None || !bHover) { return false; }
	const wbg::Core& Core = Game->Core();
	const int32 Tx = HoverTile.X, Ty = HoverTile.Y;
	const wbg::Tile T = Core.tile(Tx, Ty);
	switch (Tool)
	{
	case EWbTool::Track:
	{
		const bool bRem = bRemove || (bDragging ? bCtrlDrag : Game->bCtrlHeld);
		C.kind = bRem ? wbg::CmdKind::RemoveTrack : wbg::CmdKind::BuildTrack;
		if (bDragging)
		{
			C.x = DragStart.X; C.y = DragStart.Y; C.x1 = Tx; C.y1 = Ty;
			C.piece = Core.drag_piece(DragStart.X, DragStart.Y, DragFx, DragFy, Tx, Ty);
		}
		else
		{
			C.x = C.x1 = Tx; C.y = C.y1 = Ty;
			const int32 Fx = FMath::Clamp(FMath::FloorToInt32(HoverFrac.X * 256.0), 0, 255), Fy = FMath::Clamp(FMath::FloorToInt32(HoverFrac.Y * 256.0), 0, 255);
			C.piece = bRem ? NearestPiece(Tx, Ty, HoverFrac.X, HoverFrac.Y, true) : Core.drag_piece(Tx, Ty, Fx, Fy, Tx, Ty);
			if (C.piece == 0xFF) { return false; }    // removing, and no track on this tile
		}
		return true;
	}
	case EWbTool::Raise:
	case EWbTool::Lower:
		C.kind = Tool == EWbTool::Raise ? wbg::CmdKind::Raise : wbg::CmdKind::Lower;
		if (bDragging) { for (const FIntPoint& P : DragPoints) { C.points.push_back(wbg::TileRef{ P.X, P.Y }); } }
		else { C.points.push_back(wbg::TileRef{ HoverPoint.X, HoverPoint.Y }); }
		return true;
	case EWbTool::Bridge:
		if (bRemove)
		{
			if (!T.bridge_head) { return false; }
			C.kind = wbg::CmdKind::RemoveBridge; C.x = Tx; C.y = Ty;
			return true;
		}
		if (bDragging)
		{
			// Along the row or column of the first head, whichever the pointer is further along.
			FIntPoint B(Tx, Ty);
			if (FMath::Abs(Tx - DragStart.X) >= FMath::Abs(Ty - DragStart.Y)) { B.Y = DragStart.Y; } else { B.X = DragStart.X; }
			if (B != DragStart)
			{
				C.kind = wbg::CmdKind::BuildBridge; C.x = DragStart.X; C.y = DragStart.Y; C.x1 = B.X; C.y1 = B.Y;
				return true;
			}
		}
		return false;
	case EWbTool::Tunnel:
	{
		if (bRemove)
		{
			if (!T.tunnel_mouth) { return false; }
			C.kind = wbg::CmdKind::RemoveTunnel; C.x = Tx; C.y = Ty;
			return true;
		}
		// Only a plain incline can be an entrance: elsewhere the tool says what to point at, without a red ghost.
		const int32 h[4] = { Core.point(Tx, Ty), Core.point(Tx + 1, Ty), Core.point(Tx, Ty + 1), Core.point(Tx + 1, Ty + 1) };
		const int32 Lo = FMath::Min(FMath::Min(h[0], h[1]), FMath::Min(h[2], h[3])), Hi = FMath::Max(FMath::Max(h[0], h[1]), FMath::Max(h[2], h[3]));
		const bool bIncline = Hi == Lo + 1 && ((h[0] == h[1] && h[2] == h[3]) || (h[0] == h[2] && h[1] == h[3]));
		if (!bIncline) { return false; }
		C.kind = wbg::CmdKind::BuildTunnel; C.x = Tx; C.y = Ty;
		return true;
	}
	case EWbTool::Station:
	{
		const FIntPoint A = bDragging ? DragStart : HoverTile;
		C.kind = bRemove ? wbg::CmdKind::RemoveStation : wbg::CmdKind::BuildStation;
		C.x = A.X; C.y = A.Y; C.x1 = Tx; C.y1 = Ty; C.dir = uint8(StationAxis);
		if (bRemove && !bDragging && !T.station) { return false; }
		return true;
	}
	case EWbTool::Depot:
	{
		if (bRemove)
		{
			if (!T.depot) { return false; }
			C.kind = wbg::CmdKind::RemoveDepot; C.x = Tx; C.y = Ty;
			return true;
		}
		C.kind = wbg::CmdKind::BuildDepot; C.x = Tx; C.y = Ty;
		int32 Exit = DepotExit;
		if (!bDepotExitSet)
		{
			// The exit faces the nearest track that could join it (an edge whose neighbour has a piece reaching that
			// edge), else the edge nearest the pointer (docs/steps/1b section 3).
			static const FIntPoint Nb[4] = { FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1) };
			static const uint8 Reach[4] = { (1 << 0) | (1 << 3) | (1 << 5), (1 << 0) | (1 << 2) | (1 << 4), (1 << 1) | (1 << 4) | (1 << 5), (1 << 1) | (1 << 2) | (1 << 3) };
			// pieces of the neighbour that touch the shared edge: W neighbour's E edge (WE, SE, NE), E neighbour's W edge
			// (WE, SW, NW), S neighbour's N edge (SN, NW, NE), N neighbour's S edge (SN, SW, SE)
			const double Dist[4] = { HoverFrac.X, 1.0 - HoverFrac.X, HoverFrac.Y, 1.0 - HoverFrac.Y };
			double Best = 1e9;
			int32 Pick = -1;
			for (int32 e = 0; e < 4; ++e)
			{
				const wbg::Tile N = Core.tile(Tx + Nb[e].X, Ty + Nb[e].Y);
				// any track there counts (the depot lays the joining pieces), the pieces reaching this edge first
				if (!N.pieces && !N.station) { continue; }
				if (!(N.pieces & Reach[e])) { if (Dist[e] + 0.5 < Best) { Best = Dist[e] + 0.5; Pick = e; } continue; }
				if (Dist[e] < Best) { Best = Dist[e]; Pick = e; }
			}
			if (Pick < 0) { for (int32 e = 0; e < 4; ++e) { if (Dist[e] < Best) { Best = Dist[e]; Pick = e; } } }
			Exit = Pick;
			const_cast<FWbTools*>(this)->DepotExit = Exit;
		}
		C.dir = uint8(Exit);
		return true;
	}
	case EWbTool::Train:
	{
		if (bRemove)
		{
			const std::vector<uint32> On = Core.trains_on_tile(Tx, Ty);
			if (On.empty()) { return false; }
			C.kind = wbg::CmdKind::RemoveTrain; C.id = On[0];
			return true;
		}
		const uint8 P = NearestPiece(Tx, Ty, HoverFrac.X, HoverFrac.Y, true);
		if (P == 0xFF) { return false; }
		C.kind = wbg::CmdKind::PlaceTrain; C.x = Tx; C.y = Ty; C.piece = P;
		// The train heads the way the pointer lies from the piece's middle.
		const FVector2D A = Mid[From[P]], B = Mid[To[P]];
		C.reverse = FVector2D::DotProduct(HoverFrac - (A + B) * 0.5, B - A) < 0.0;
		return true;
	}
	default:
		return false;
	}
}

void FWbTools::ClearShown()
{
	bHasPreview = false;
	bPreviewOk = false;
	Preview = wbg::Result();
	Tag.Reset();
	if (AWbRail* Rail = Game->GetRail()) { Rail->ClearPreview(); }
}

void FWbTools::Show(const wbg::Cmd& C, const TArray<wbg::PieceRef>& ExtraRed)
{
	wbg::Core& Core = Game->Core();
	Preview = Core.preview(C);
	bHasPreview = true;
	bPreviewOk = Preview.ok;
	// Pointing at track that is already there is not a mistake: nothing is shown.
	const bool bQuiet = !bDragging && !Preview.ok && (Preview.key == "nothing_to_build" || Preview.key == "nothing_to_remove");
	if (bQuiet) { Game->GetRail()->ClearPreview(); bHasPreview = false; Tag.Reset(); return; }
	Game->GetRail()->ShowPreview(Core, Core.preview_core(), Preview, ExtraRed);
	Tag.Reset();
	if (!Preview.ok) { return; }
	// land adjusts (docs/rules/13-land-adjusts.md): the price says what the land costs ("12 tiles · £1,450, of which land £310")
	const int64 LandPart = Preview.price.land;
	const bool bBuild = C.kind == wbg::CmdKind::BuildTrack || C.kind == wbg::CmdKind::BuildBridge || C.kind == wbg::CmdKind::BuildTunnel || C.kind == wbg::CmdKind::BuildStation || C.kind == wbg::CmdKind::BuildDepot;
	const FString Price = Money(Preview.price.total()) + (bBuild && LandPart > 0 ? FString(TEXT(", of which land ")) + Money(LandPart) : FString());
	auto Tiles = [](const std::vector<wbg::PieceRef>& V) { TSet<FIntPoint> S; for (const wbg::PieceRef& P : V) { S.Add(FIntPoint(P.x, P.y)); } return S.Num(); };
	switch (C.kind)
	{
	case wbg::CmdKind::BuildTrack:
		Tag = FString::Printf(TEXT("%d %s · %s"), Tiles(Preview.pieces_added), Tiles(Preview.pieces_added) == 1 ? TEXT("tile") : TEXT("tiles"), *Price);
		if (!Preview.crossings_added.empty()) { Tag += TEXT(" · level crossing"); }     // world-game
		break;
	case wbg::CmdKind::RemoveTrack: Tag = FString::Printf(TEXT("%d %s · %s"), Tiles(Preview.pieces_removed), Tiles(Preview.pieces_removed) == 1 ? TEXT("tile") : TEXT("tiles"), *Price); break;
	case wbg::CmdKind::BuildBridge:
		if (Preview.bridges_added.size() > 0)
		{
			const wbg::Bridge& B = Preview.bridges_added[0];
			Tag = FString::Printf(TEXT("%d tiles · %s"), FMath::Abs(B.bx - B.ax) + FMath::Abs(B.by - B.ay) + 1, *Price);
		}
		break;
	case wbg::CmdKind::BuildTunnel:
		if (Preview.tunnels_added.size() > 0)
		{
			const wbg::Tunnel& T = Preview.tunnels_added[0];
			Tag = FString::Printf(TEXT("%d tiles · %s"), FMath::Abs(T.bx - T.ax) + FMath::Abs(T.by - T.ay) + 1, *Price);
		}
		break;
	case wbg::CmdKind::BuildStation:
	{
		const int32 Wx = FMath::Abs(C.x1 - C.x) + 1, Wy = FMath::Abs(C.y1 - C.y) + 1;
		const int32 Tracks = C.dir == 0 ? Wy : Wx, Long = C.dir == 0 ? Wx : Wy;
		FString Name;
		if (Preview.stations_added.size() > 0) { Name = UTF8_TO_TCHAR(Preview.stations_added[0].name.c_str()); }
		else if (Preview.station) { for (const wbg::Station& St : Core.stations()) { if (St.id == Preview.station) { Name = UTF8_TO_TCHAR(St.name.c_str()); } } }
		Tag = FString::Printf(TEXT("%d %s, %d long · %s"), Tracks, Tracks == 1 ? TEXT("track") : TEXT("tracks"), Long, *Price);
		if (!Name.IsEmpty()) { Tag = Name + TEXT(" · ") + Tag; }
		break;
	}
	case wbg::CmdKind::BuildDepot: Tag = FString::Printf(TEXT("Depot · %s"), *Price); break;
	case wbg::CmdKind::PlaceTrain: Tag = TEXT("Train"); break;
	case wbg::CmdKind::RemoveTrain: Tag = TEXT("Remove train"); break;
	default: Tag = Price; break;
	}
}

void FWbTools::UpdateHover()
{
	// Where the pointer is on the map (none while it is over the interface or off the window).
	bHover = false;
	AWbCameraRig* Rig = Game->GetRig();
	AWbLand* Land = Game->GetLand();
	if (Rig && Land && Game->bPointerIn && !Game->Hud().WantsPointer(Game->Pointer) && Game->GetScreen() == EWbScreen::None)
	{
		FVector O, D;
		Rig->Ray(Game->Pointer, O, D);
		if (Land->Trace(O, D, HitUE))
		{
			const FVector M = Wb::ToMap(HitUE);
			bHover = true;
			HoverTile = FIntPoint(FMath::Clamp(FMath::FloorToInt32(M.X), 0, Land->MapW() - 1), FMath::Clamp(FMath::FloorToInt32(M.Y), 0, Land->MapH() - 1));
			HoverFrac = FVector2D(FMath::Clamp(M.X - HoverTile.X, 0.0, 1.0), FMath::Clamp(M.Y - HoverTile.Y, 0.0, 1.0));
			HoverPoint = FIntPoint(FMath::RoundToInt32(M.X), FMath::RoundToInt32(M.Y));
		}
	}
}

void FWbTools::Tick()
{
	UpdateHover();
	if (Tool == EWbTool::Pick)
	{
		// the station or depot under the pointer (a station's name sign counts too: the interface reports it)
		PickStation = Game->Hud().HoveredSign();
		PickDepot = 0;
		if (!PickStation && bHover)
		{
			const wbg::Tile T = Game->Core().tile(HoverTile.X, HoverTile.Y);
			PickStation = T.station;
			PickDepot = T.depot;
		}
		if (bHasPreview) { ClearShown(); }
		UpdateHint();
		return;
	}
	if (bDragging && bHover && (Tool == EWbTool::Raise || Tool == EWbTool::Lower) && (DragPoints.Num() == 0 || DragPoints.Last() != HoverPoint) && !DragPoints.Contains(HoverPoint))
	{
		DragPoints.Add(HoverPoint);
	}
	wbg::Cmd C;
	TArray<wbg::PieceRef> ExtraRed;
	const bool bCmd = CommandNow(C, ExtraRed);
	const uint64 Rev = Game->Core().revision();
	if (!bCmd)
	{
		if (bHaveLast || bHasPreview) { ClearShown(); }
		bHaveLast = false;
	}
	else if (!bHaveLast || !SameCmd(C, Last) || Rev != LastRevision)
	{
		Show(C, ExtraRed);
		Last = C;
		bHaveLast = true;
		LastRevision = Rev;
	}
	UpdateHint();
}

void FWbTools::Press(bool bCtrl)
{
	UpdateHover();
	if (Tool == EWbTool::Pick)
	{
		// Add stop: a click on a station (its platforms or its sign) or a depot adds it to the train's orders.
		if (PickStation || PickDepot) { Game->AddOrderPicked(PickStation, PickDepot); }
		return;
	}
	if (!bHover || Tool == EWbTool::None) { return; }
	bDragging = true;
	bCtrlDrag = bCtrl;
	DragStart = HoverTile;
	DragFx = FMath::Clamp(FMath::FloorToInt32(HoverFrac.X * 256.0), 0, 255);
	DragFy = FMath::Clamp(FMath::FloorToInt32(HoverFrac.Y * 256.0), 0, 255);
	DragPoints.Reset();
	DragPoints.Add(HoverPoint);
	bHaveLast = false;
	Tick();
}

void FWbTools::Release()
{
	if (!bDragging) { return; }
	UpdateHover();
	wbg::Cmd C;
	TArray<wbg::PieceRef> ExtraRed;
	const bool bCmd = CommandNow(C, ExtraRed);
	bDragging = false;
	DragPoints.Reset();
	if (bCmd)
	{
		// Exactly the command the preview showed.
		LastExec = Game->Exec(C);
		bLastExecOk = LastExec.ok;
		++ExecCount;
		if (!LastExec.ok) { UE_LOG(LogWb, Display, TEXT("LogWb: tool %s refused: %s"), Name(Tool), UTF8_TO_TCHAR(LastExec.text.c_str())); }
		else if (LastExec.price.total() != 0) { Game->Hud().AddFloat(Money(LastExec.price.total()), HitUE); }
		// A placed train or a single tunnel puts nothing more in hand; the tool stays, as TTD's do.
	}
	else { LastExec = wbg::Result(); LastExec.text = "Nothing to do there."; bLastExecOk = false; ++ExecCount; }
	ClearShown();
	bHaveLast = false;
	Tick();
}

void FWbTools::Cancel()
{
	if (bDragging) { bDragging = false; DragPoints.Reset(); ClearShown(); bHaveLast = false; return; }
	SetTool(EWbTool::None);
}

void FWbTools::UpdateHint()
{
	bHintIsReason = false;
	if (bHasPreview && !Preview.ok && !Preview.text.empty())
	{
		Hint = UTF8_TO_TCHAR(Preview.text.c_str());
		bHintIsReason = true;
		return;
	}
	if (bHasPreview && Preview.ok && !Preview.pieces_refused.empty() && !Preview.text.empty())
	{
		Hint = UTF8_TO_TCHAR(Preview.text.c_str());
		bHintIsReason = true;
		return;
	}
	if (bHasPreview && Preview.ok && !Preview.points_refused.empty())
	{
		Hint = UTF8_TO_TCHAR(Preview.text.c_str());
		bHintIsReason = !Hint.IsEmpty();
		if (bHintIsReason) { return; }
	}
	// land adjusts: a piece left on a foundation says what kept the land from moving ("The road here keeps the land
	// from moving.")
	if (bHasPreview && Preview.ok && Preview.pieces_refused.empty() && !Preview.foundations_added.empty() && !Preview.text.empty())
	{
		// held only by track already there: say it in words that fit a foundation (round 2)
		Hint = Preview.key == "track_would_move" ? FString(TEXT("Track already here keeps the land from moving: the new piece gets a foundation."))
			: FString(UTF8_TO_TCHAR(Preview.text.c_str()));
		return;
	}
	// land adjusts: say what happens to the land
	if (bHasPreview && Preview.ok && !Preview.points_moved.empty() && Tool != EWbTool::Raise && Tool != EWbTool::Lower)
	{
		const TCHAR* Say = nullptr;
		switch (Tool)
		{
		case EWbTool::Track: Say = TEXT("The land is shaped to carry the track."); break;
		case EWbTool::Station: Say = TEXT("The land is levelled for the station."); break;
		case EWbTool::Depot: Say = TEXT("The land is levelled for the depot."); break;
		case EWbTool::Bridge: Say = TEXT("The land is shaped for the bridge's ends."); break;
		case EWbTool::Tunnel: Say = TEXT("The land is shaped for the tunnel's mouth."); break;
		default: break;
		}
		if (Say) { Hint = Say; return; }
	}
	switch (Tool)
	{
	case EWbTool::Track: Hint = bRemove ? TEXT("Drag over track to remove it.") : TEXT("Drag to lay track. Ctrl+drag removes. Ctrl+Z undoes."); break;
	case EWbTool::Bridge: Hint = bRemove ? TEXT("Click a bridge end to remove the bridge.") : TEXT("Press on one end of the bridge and drag along the row to the other end."); break;
	case EWbTool::Tunnel: Hint = bRemove ? TEXT("Click a tunnel mouth to remove the tunnel.") : TEXT("Point at a plain slope: the tunnel goes into the hill. Click to build."); break;
	case EWbTool::Raise: Hint = TEXT("Click a corner to raise it. Drag to raise an area."); break;
	case EWbTool::Lower: Hint = TEXT("Click a corner to lower it. Drag to lower an area."); break;
	case EWbTool::Train: Hint = bRemove ? TEXT("Click a train to remove it.") : TEXT("Click a piece of track to put a train on it."); break;
	case EWbTool::Station: Hint = bRemove ? TEXT("Drag over platforms to remove them.") : (StationAxis == 0 ? TEXT("Drag a rectangle for the platforms. Z turns them (now west to east).") : TEXT("Drag a rectangle for the platforms. Z turns them (now south to north).")); break;
	case EWbTool::Depot: Hint = bRemove ? TEXT("Click a depot to remove it.") : TEXT("Click to build a depot. Its doors face the nearest track; Z turns it."); break;
	case EWbTool::Pick: Hint = TEXT("Click stations or a depot to add them to the orders. Esc or a right click ends."); break;
	default: Hint = TEXT("Pick a tool in the bar at the top. Right-drag moves the map, the wheel zooms, Q and E turn."); break;
	}
}
