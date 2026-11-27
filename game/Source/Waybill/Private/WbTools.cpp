#include "WbTools.h"
#include "WbChain.h"     // 2a
#include "WbChainDraw.h"     // 2a
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbRail.h"
#include "WbSignals.h"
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
	case EWbTool::Signal: return TEXT("signal");
	case EWbTool::Works: return TEXT("works");     // 2a
	default: return TEXT("none");
	}
}

EWbTool FWbTools::FromName(const FString& S)
{
	for (EWbTool T : { EWbTool::Track, EWbTool::Bridge, EWbTool::Tunnel, EWbTool::Raise, EWbTool::Lower, EWbTool::Train, EWbTool::Station, EWbTool::Depot, EWbTool::Pick, EWbTool::Signal, EWbTool::Works })
	{
		if (S == Name(T)) { return T; }
	}
	return EWbTool::None;
}

void FWbTools::Turn()
{
	if (Tool == EWbTool::Station) { StationAxis ^= 1; }
	else if (Tool == EWbTool::Works) { WorksTurn = (WorksTurn + 1) & 1; }     // the core turns a works one way (rotated)     // 2a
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
	PinnedSuggest = FIntPoint(-1, -1);     // signals-2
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

FString FWbTools::CostText(const wbg::Result& R)
{
	FString Out;
	for (const wbg::GoodCount& G : R.cost)
	{
		if (G.count == 0) { continue; }
		if (!Out.IsEmpty()) { Out += TEXT(", "); }
		Out += FString::Printf(TEXT("%s%lld %s"), G.count < 0 ? TEXT("+") : TEXT(""), (long long)FMath::Abs(G.count), UTF8_TO_TCHAR(wbg::Core::good_key(G.good).c_str()));
	}
	return Out;
}

TArray<TPair<FName, int64>> FWbTools::CostGoods(const wbg::Result& R, bool& bRefund)
{
	TArray<TPair<FName, int64>> Out;
	bRefund = false;
	for (const wbg::GoodCount& G : R.cost)
	{
		if (G.count == 0) { continue; }
		bRefund |= G.count < 0;
		Out.Add(TPair<FName, int64>(FName(*(FString(TEXT("good_")) + UTF8_TO_TCHAR(wbg::Core::good_key(G.good).c_str()))), FMath::Abs(int64(G.count))));
	}
	return Out;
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
	wbg::Cmd& Out = C;
	// signals-2: a suggestion held on screen (a tray icon led here) shows also while the pointer is over the interface
	const bool bPinned = Tool == EWbTool::Signal && bSuggest && !bRemove && PinnedSuggest.X >= 0;
	// n5-first round 2: no tool in hand, and the first chain's present step is a station, the line or the depot: its
	// ghost is this preview (a click on it builds it, UWbGame::ClickWorld)
	if (Tool == EWbTool::None)
	{
		const FWbGuide& Gd = Game->Chain().Guide();
		if (Gd.CmdKind == 0 || Gd.bQuiet || !Game->InGame()) { return false; }
		Out = wbg::Cmd(); Out.kind = wbg::CmdKind(Gd.CmdKind); Out.x = Gd.CmdX; Out.y = Gd.CmdY; Out.x1 = Gd.CmdX1; Out.y1 = Gd.CmdY1; Out.dir = uint8(Gd.CmdDir); Out.piece = uint8(Gd.CmdPiece);
		return true;
	}
	if (Tool == EWbTool::None || (!bHover && !bPinned)) { return false; }
	// step 3 round 2: the guide's ghost is the target of its own tool: over it, the preview is exactly the ghost
	// (3b: no snapping onto the guide's ghost: the preview is what the player drags; the ghost shows where)

	if (!bHover) { return SignalCommand(Out); }
	const wbg::Core& Core = Game->Core();
	const int32 Tx = HoverTile.X, Ty = HoverTile.Y;
	const wbg::Tile T = Core.tile(Tx, Ty);
	// playtest 2a finding 21: one Remove. With Remove on, whatever lies under the pointer goes: a station's platforms
	// (a drag takes a rectangle of them), a depot, a works, a bridge, a tunnel, a signal; else track, by the drag's rule.
	if (bRemove && Tool != EWbTool::Signal && Tool != EWbTool::Train && RemoveCommand(C)) { return true; }
	switch (Tool)
	{
	case EWbTool::Track:
	{
		const bool bRem = bRemove || (bDragging ? bCtrlDrag : Game->bCtrlHeld);
		C.kind = bRem ? wbg::CmdKind::RemoveTrack : wbg::CmdKind::BuildTrack;
		// playtest (2026-11-22): a removing click (Ctrl+click, or a click with Remove) is a drag that never left its tile;
		// it took the piece from the drag's rule and missed the piece under the pointer ("There is no track to remove
		// here." on a tile with track). Removing on the pressed tile picks the nearest piece, as hovering does.
		if (bDragging && !(bRem && Tx == DragStart.X && Ty == DragStart.Y))
		{
			C.x = DragStart.X; C.y = DragStart.Y; C.x1 = Tx; C.y1 = Ty;
			C.piece = Core.drag_piece(DragStart.X, DragStart.Y, DragFx, DragFy, Tx, Ty);
			// step 3 round 2 (the newcomer's finding 2) and s3c-track (the M16 video): a drag that starts or ends on or
			// beside track, or within a tile of a platform's open end, joins it: of the commands of the same intent the one
			// leaving the fewest loose ends (JoinTrack); never a stub beside the track
			if (!bRem) { JoinTrack(C, DragStart, FIntPoint(Tx, Ty)); }
		}
		else
		{
			C.x = C.x1 = Tx; C.y = C.y1 = Ty;
			const int32 Fx = FMath::Clamp(FMath::FloorToInt32(HoverFrac.X * 256.0), 0, 255), Fy = FMath::Clamp(FMath::FloorToInt32(HoverFrac.Y * 256.0), 0, 255);
			C.piece = bRem ? NearestPiece(Tx, Ty, HoverFrac.X, HoverFrac.Y, true) : Core.drag_piece(Tx, Ty, Fx, Fy, Tx, Ty);
			if (C.piece == 0xFF)
			{
				// removing, and no track on this tile: hovering shows nothing; a press asks the core by the drag's rule, so
				// the player is told why ("A town's road cannot be cleared", smoke_world) instead of "Nothing to do there."
				if (!bDragging) { return false; }
				C.x = DragStart.X; C.y = DragStart.Y; C.x1 = Tx; C.y1 = Ty;
				C.piece = Core.drag_piece(DragStart.X, DragStart.Y, DragFx, DragFy, Tx, Ty);
			}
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
				C.bridge_kind = BridgeKind;     // step 3: the girder bridge or the brick viaduct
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
		// right after a tunnel is dug the pointer still rests on its mouth: no red "a tunnel is in the way" until it moves
		// (playtest 2b finding 8, as for the works); any other tile ends the quiet
		if (InQuiet()) { return false; }
		QuietTile = FIntPoint(-1, -1);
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
		// s3b-game-c1 (the blind tester: the drags along the guide's station refused twice, none of four builds by eye):
		// while the guide shows a place for a station, a drag that stays within a tile of it and covers at least half
		// of it builds exactly that place
		if (!bRemove && bDragging)
		{
			const FWbGuide& Gd = Game->Chain().Guide();
			if (wbg::CmdKind(Gd.CmdKind) == wbg::CmdKind::BuildStation && !Gd.bQuiet)
			{
				const int32 Gx0 = FMath::Min(Gd.CmdX, Gd.CmdX1), Gy0 = FMath::Min(Gd.CmdY, Gd.CmdY1), Gx1 = FMath::Max(Gd.CmdX, Gd.CmdX1), Gy1 = FMath::Max(Gd.CmdY, Gd.CmdY1);
				const int32 Dx0 = FMath::Min(A.X, Tx), Dy0 = FMath::Min(A.Y, Ty), Dx1 = FMath::Max(A.X, Tx), Dy1 = FMath::Max(A.Y, Ty);
				const bool bNear = Dx0 >= Gx0 - 1 && Dy0 >= Gy0 - 1 && Dx1 <= Gx1 + 1 && Dy1 <= Gy1 + 1;
				const int32 Ox = FMath::Max(0, FMath::Min(Dx1, Gx1) - FMath::Max(Dx0, Gx0) + 1), Oy = FMath::Max(0, FMath::Min(Dy1, Gy1) - FMath::Max(Dy0, Gy0) + 1);
				const int32 Ga = (Gx1 - Gx0 + 1) * (Gy1 - Gy0 + 1);
				if (bNear && Ox * Oy * 2 >= Ga)
				{
					C.x = Gd.CmdX; C.y = Gd.CmdY; C.x1 = Gd.CmdX1; C.y1 = Gd.CmdY1; C.dir = uint8(Gd.CmdDir);
				}
			}
		}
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
	case EWbTool::Signal:
		return SignalCommand(C);
	case EWbTool::Works:     // 2a: a works on the footprint round the pointer, or (remove) the works under it
	{
		if (bRemove)
		{
			const FWbSite* S = Game->Chain().SiteAt(Tx, Ty);
			if (!S || S->Kind != EWbSiteKind::Works) { return false; }
			C.kind = wbg::CmdKind::RemoveWorks; C.x = Tx; C.y = Ty;
			return true;
		}
		// right after a works is placed the pointer still rests on it: no red "a works is in the way" until it moves
		if (InQuiet()) { return false; }
		QuietTile = FIntPoint(-1, -1);
		const FIntRect R = WorksTiles();
		C.kind = wbg::CmdKind::PlaceWorks; C.x = R.Min.X; C.y = R.Min.Y; C.dir = uint8(WorksTurn & 1);
		C.target = Game->Chain().WorksKinds().IsValidIndex(Game->Chain().GetWorksKind()) ? Game->Chain().WorksKinds()[Game->Chain().GetWorksKind()].CoreKind : 1;
		if (OnGuideGhost()) { const FWbGuide& Gd = Game->Chain().Guide(); C.x = Gd.GhostX; C.y = Gd.GhostY; C.dir = uint8(Gd.GhostTurn & 1); }     // n5-first: it snaps to the guide's ghost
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

bool FWbTools::RemoveCommand(wbg::Cmd& C) const
{
	const wbg::Core& Core = Game->Core();
	const FIntPoint A = bDragging ? DragStart : HoverTile;     // what the press was on decides
	const wbg::Tile At = Core.tile(A.X, A.Y);
	if (At.station)
	{
		C.kind = wbg::CmdKind::RemoveStation; C.x = A.X; C.y = A.Y; C.x1 = HoverTile.X; C.y1 = HoverTile.Y; C.dir = uint8(StationAxis);
		return true;
	}
	if (At.depot) { C.kind = wbg::CmdKind::RemoveDepot; C.x = A.X; C.y = A.Y; return true; }
	if (At.works) { C.kind = wbg::CmdKind::RemoveWorks; C.x = A.X; C.y = A.Y; return true; }     // a source: the core says it stays
	if (At.bridge_head) { C.kind = wbg::CmdKind::RemoveBridge; C.x = A.X; C.y = A.Y; return true; }
	if (At.tunnel_mouth) { C.kind = wbg::CmdKind::RemoveTunnel; C.x = A.X; C.y = A.Y; return true; }
	// a click (not a drag along a line) on a piece that carries a signal: the signal first, the track with the next click
	if (!bDragging || HoverTile == DragStart)
	{
		const int32 Fx = bDragging ? DragFx : FMath::Clamp(FMath::FloorToInt32(HoverFrac.X * 256.0), 0, 255);
		const int32 Fy = bDragging ? DragFy : FMath::Clamp(FMath::FloorToInt32(HoverFrac.Y * 256.0), 0, 255);
		uint8 Piece = 0xFF, Facing = 1;
		if (Core.signal_piece_at(A.X, A.Y, Fx, Fy, Piece, Facing))
		{
			for (const wbg::SignalAt& S : Core.signals_on(A.X, A.Y))
			{
				if (S.piece == Piece) { C.kind = wbg::CmdKind::RemoveSignal; C.x = A.X; C.y = A.Y; C.piece = Piece; return true; }
			}
		}
	}
	// under a bridge with no track of its own: the bridge above
	if (At.under_bridge && !At.pieces)
	{
		for (const wbg::Bridge& B : Core.bridges())
		{
			const bool bOn = B.axis == 0 ? (A.Y == B.ay && A.X > FMath::Min(B.ax, B.bx) && A.X < FMath::Max(B.ax, B.bx)) : (A.X == B.ax && A.Y > FMath::Min(B.ay, B.by) && A.Y < FMath::Max(B.ay, B.by));
			if (bOn) { C.kind = wbg::CmdKind::RemoveBridge; C.x = B.ax; C.y = B.ay; return true; }
		}
	}
	return false;
}

// ------------------------------------------------------------------------------------------------ 1c: the signal tool

bool FWbTools::SignalCommand(wbg::Cmd& C) const
{
	const wbg::Core& Core = Game->Core();
	const int32 Tx = HoverTile.X, Ty = HoverTile.Y;
	if (bSuggest && !bRemove)
	{
		// the helper: the junction, station approach, loop or line under the pointer, placed as one undo step
		C.kind = wbg::CmdKind::PlaceSuggested; C.x = Tx; C.y = Ty;
		// signals-2: track, a station or a depot under the pointer answers for itself; anywhere else the suggestion a tray
		// icon led to stays in hand
		// right after a click placed the suggestion the pointer still rests there: nothing is said until it moves (a red
		// "already in place" read as a refusal of what had just been built)
		if (bHover && HoverTile == SuggestTile) { return false; }
		SuggestTile = FIntPoint(-1, -1);
		const bool bOwn = bHover && (Core.tile(Tx, Ty).pieces != 0 || Core.tile(Tx, Ty).station != 0 || Core.tile(Tx, Ty).depot != 0);
		if (!bOwn && PinnedSuggest.X >= 0) { C.x = PinnedSuggest.X; C.y = PinnedSuggest.Y; return true; }
		return bOwn;
	}
	const bool bMoved = bDragging && (DragStart.X != Tx || DragStart.Y != Ty);
	const bool bRem = bRemove || (bMoved && bCtrlDrag);
	if (bMoved)
	{
		// the drag: a row along the line from the pressed piece, every N tiles (Ctrl+drag or Remove: takes them off)
		if (DragPiece == 0xFF) { return false; }
		C.kind = bRem ? wbg::CmdKind::RemoveSignals : wbg::CmdKind::BuildSignals;
		C.x = DragStart.X; C.y = DragStart.Y; C.x1 = Tx; C.y1 = Ty; C.piece = DragPiece; C.dir = DragDir;
		C.sig_kind = uint8(SignalKind); C.index = SignalEvery;
		return true;
	}
	const FIntPoint At = bDragging ? DragStart : HoverTile;
	const int32 Fx = bDragging ? DragFx : FMath::Clamp(FMath::FloorToInt32(HoverFrac.X * 256.0), 0, 255);
	const int32 Fy = bDragging ? DragFy : FMath::Clamp(FMath::FloorToInt32(HoverFrac.Y * 256.0), 0, 255);
	if (bRem)
	{
		uint8 Piece = 0xFF, Facing = 1;
		if (!Core.signal_piece_at(At.X, At.Y, Fx, Fy, Piece, Facing)) { return false; }
		bool bThere = false;
		for (const wbg::SignalAt& S : Core.signals_on(At.X, At.Y)) { bThere |= S.piece == Piece; }
		if (!bThere) { return false; }
		C.kind = wbg::CmdKind::RemoveSignal; C.x = At.X; C.y = At.Y; C.piece = Piece;
		return true;
	}
	// TTD's click: a new signal facing the pointer's side; on a signal the next facing; Ctrl+click the next kind
	return Core.signal_click(At.X, At.Y, Fx, Fy, SignalKind, bDragging ? bCtrlDrag : Game->bCtrlHeld, C);
}

void FWbTools::ShowSignal(const wbg::Cmd& C)
{
	AWbSignals* Sg = Game->GetSignals();
	if (!Sg) { return; }
	wbg::Core& Core = Game->Core();
	Sg->ClearGhost();
	if (C.kind == wbg::CmdKind::PlaceSuggested)
	{
		// the ghost of what the helper would place, each signal with its reason
		Suggestion = Core.suggest(C.x, C.y);
		int32 N = 0;
		std::vector<wbg::SignalAt> Want, Gone;
		for (const wbg::SuggestedSignal& S : Suggestion.signals) { if (!S.exists) { Want.push_back(S.signal); ++N; } }
		for (const wbg::SignalAt& S : Suggestion.remove) { Gone.push_back(S); }
		// signals-2 (2b): a passing place (a second platform, a passing loop) is previewed like any build: its track and
		// platform as a ghost from the state it would make, the land it would shape, the cost at the pointer
		const bool bBuilds = Suggestion.known && Suggestion.builds;
		const wbg::Result R = Suggestion.known && (N > 0 || bBuilds) ? Core.preview(C) : wbg::Result();
		if (bBuilds) { Game->GetRail()->ShowPreview(Core, Core.preview_core(), R, TArray<wbg::PieceRef>()); }
		else if (Suggestion.layout == 7)
		{
			// no room for a passing place: the tile in the way in red
			TArray<wbg::PieceRef> Red;
			wbg::PieceRef P; P.x = Suggestion.blocked_x; P.y = Suggestion.blocked_y; P.piece = 0;
			Red.Add(P);
			Game->GetRail()->ShowPreview(Core, Core, wbg::Result(), Red);
		}
		Sg->ShowGhost(AWbSignals::ViewsOf(Core.preview_core(), Want), AWbSignals::ViewsOf(Core, Gone), !bBuilds || R.ok);
		for (const wbg::SuggestedSignal& S : Suggestion.signals)
		{
			if (S.exists || bBuilds) { continue; }     // a proposal says itself in one line: no sentence per signal
			for (const wbg::SignalView& V : AWbSignals::ViewsOf(Core.preview_core(), { S.signal }))
			{
				if ((V.backward ? 2 : 1) & S.signal.facing) { Sg->Reasons.Add({ AWbSignals::ViewXf(V).TransformPosition(FVector(0, 260, 860)), UTF8_TO_TCHAR(S.reason.c_str()) }); }
			}
		}
		for (const wbg::TileRef& T : Suggestion.area) { Sg->SuggestArea.Add(FIntPoint(T.x, T.y)); }
		bPreviewOk = Suggestion.known && (N > 0 || bBuilds) && R.ok;
		Preview = R;
		if (!Suggestion.known) { Preview.ok = false; Preview.text = Suggestion.text.empty() ? "This layout is unusual: signal it by hand." : Suggestion.text; }
		else if (N == 0 && !bBuilds) { Preview.ok = false; Preview.text = "These signals are already in place."; }
		Tag = bPreviewOk ? FString::Printf(TEXT("%d %s"), N, N == 1 ? TEXT("signal") : TEXT("signals")) : FString();
		if (bBuilds)     // signals-2: what it is in a word, and what it costs in goods (track and a small station are free)
		{
			Tag = Suggestion.platforms.empty() ? TEXT("Passing loop") : TEXT("Platform");
			if (N) { Tag += FString::Printf(TEXT(" · %d %s"), N, N == 1 ? TEXT("signal") : TEXT("signals")); }
		}
		if ((bPreviewOk || bBuilds) && !CostText(R).IsEmpty()) { Tag += TEXT(" · ") + CostText(R); }
		bHasPreview = true;
		return;
	}
	Preview = Core.preview(C);
	bHasPreview = true;
	bPreviewOk = Preview.ok;
	TArray<wbg::SignalView> Add = AWbSignals::ViewsOf(Core.preview_core(), Preview.signals_added);
	const TArray<wbg::SignalView> Rem = AWbSignals::ViewsOf(Core, Preview.signals_removed);
	Sg->ShowGhost(Add, Rem, Preview.ok);
	Tag.Reset();
	if (!Preview.ok) { return; }
	const int32 N = int32(Preview.signals_added.size()), Nr = int32(Preview.signals_removed.size());
	switch (C.kind)
	{
	case wbg::CmdKind::BuildSignals: Tag = FString::Printf(TEXT("%d %s · every %d tiles"), N, N == 1 ? TEXT("signal") : TEXT("signals"), C.index); break;
	case wbg::CmdKind::RemoveSignal: case wbg::CmdKind::RemoveSignals: Tag = FString::Printf(TEXT("Remove %d %s"), Nr, Nr == 1 ? TEXT("signal") : TEXT("signals")); break;
	default:
		if (N) { const wbg::SignalAt& S = Preview.signals_added[0]; Tag = FString(AWbSignals::KindName(S.kind)) + (S.facing == 3 ? TEXT(" · both ways") : TEXT("")); }
		break;
	}
	if (!CostText(Preview).IsEmpty()) { Tag += TEXT(" · ") + CostText(Preview); }     // 2a: goods, no money
}

bool FWbTools::SignalAction(const FString& Id)
{
	if (Id.StartsWith(TEXT("sig_kind_"))) { SignalKind = wbg::SignalKind(FMath::Clamp(FCString::Atoi(*Id.RightChop(9)), 0, 5)); bSuggest = false; if (Tool != EWbTool::Signal) { SetTool(EWbTool::Signal); } bHaveLast = false; UpdateHint(); return true; }
	if (Id == TEXT("sig_suggest")) { if (Tool != EWbTool::Signal) { SetTool(EWbTool::Signal); } bSuggest = !bSuggest; PinnedSuggest = FIntPoint(-1, -1); bRemove = false; bHaveLast = false; ClearShown(); UpdateHint(); return true; }
	if (Id == TEXT("sig_every")) { static const int32 Steps[] = { 2, 3, 4, 5, 6, 8 }; int32 i = 0; while (i < 6 && Steps[i] <= SignalEvery) { ++i; } SignalEvery = Steps[i % 6]; bHaveLast = false; return true; }
	return false;
}

// signals-2 (2b): a tray icon (a train held in its depot, trains that wait for each other) leads to the helper's answer
bool FWbTools::SuggestAt(FIntPoint Tile)
{
	const wbg::Core& Core = Game->Core();
	// the hint that lies there knows where its fix is asked (a train held in a depot: the depot)
	FIntPoint At = Tile;
	bool bLocked = false;
	for (const wbg::Hint& H : Core.hints())
	{
		if (H.x != Tile.X || H.y != Tile.Y) { continue; }
		if (H.has_fix) { At = FIntPoint(H.fix_x, H.fix_y); }
		bLocked |= H.locked_by != 0;
	}
	if (bLocked) { return false; }     // signals are not researched yet: the icon shows the node instead
	const wbg::Suggestion S = Core.suggest(At.X, At.Y);
	int32 New = 0;
	for (const wbg::SuggestedSignal& G : S.signals) { New += G.exists ? 0 : 1; }
	if (!S.known || !(S.builds || New > 0 || !S.remove.empty())) { return false; }
	SetTool(EWbTool::Signal);
	bSuggest = true;
	bRemove = false;
	PinnedSuggest = At;
	bHaveLast = false;
	// the camera goes to what would be built, not to where the train waits
	if (Game->GetRig() && S.area.size() > 0)
	{
		double X = 0, Y = 0;
		for (const wbg::TileRef& T : S.area) { X += T.x + 0.5; Y += T.y + 0.5; }
		Game->GetRig()->Target().Focus.X = X / double(S.area.size()) * Wb::TileUU;
		Game->GetRig()->Target().Focus.Y = -Y / double(S.area.size()) * Wb::TileUU;
		Game->bFollow = false;
	}
	UpdateHint();
	return true;
}

void FWbTools::ClearShown()
{
	if (AWbSignals* Sg = Game->GetSignals()) { Sg->ClearGhost(); }
	Suggestion = wbg::Suggestion();
	bHasPreview = false;
	bPreviewOk = false;
	Preview = wbg::Result();
	Tag.Reset();
	if (AWbRail* Rail = Game->GetRail()) { Rail->ClearPreview(); }
	if (AWbChainDraw* Cd = Game->GetChainDraw()) { Cd->ShowGhost(false); Cd->ShowReach(false); }     // 2a
}

bool FWbTools::IsCmdGhostTool() const
{
	const FWbGuide& Gd = Game->Chain().Guide();
	if (Gd.CmdKind == 0 || Gd.bQuiet || bRemove || !Game->InGame()) { return false; }
	const wbg::CmdKind K = wbg::CmdKind(Gd.CmdKind);
	return (K == wbg::CmdKind::BuildStation && Tool == EWbTool::Station) || (K == wbg::CmdKind::BuildTrack && Tool == EWbTool::Track) || (K == wbg::CmdKind::BuildDepot && Tool == EWbTool::Depot);
}

bool FWbTools::OnCmdGhost() const
{
	if (!bHover || (bDragging && !(GhostPress == 1 && HoverTile == DragStart)) || !IsCmdGhostTool()) { return false; }
	const FWbGuide& Gd = Game->Chain().Guide();
	// a tile round a station or a line counts; a depot's ghost only on its own tile (a depot is one tile: the player's
	// own depot beside it is built where it is clicked)
	const int32 M = Gd.CmdKind == int32(wbg::CmdKind::BuildDepot) ? 0 : 1;
	const FIntRect Near(Gd.CmdTiles.Min - FIntPoint(M, M), Gd.CmdTiles.Max + FIntPoint(M, M));
	return Near.Contains(HoverTile);
}

bool FWbTools::OnHintLine() const
{
	const FWbGuide& Gd = Game->Chain().Guide();
	if (!Gd.bHintLine || Gd.HintCmds.Num() == 0 || Gd.bQuiet || !bHover || bDragging || bRemove) { return false; }
	if (Tool != EWbTool::None && Tool != EWbTool::Track) { return false; }
	for (const FWbGuideCmd& G : Gd.HintCmds)
	{
		const FIntRect R(FIntPoint(FMath::Min(G.X, G.X1) - 1, FMath::Min(G.Y, G.Y1) - 1), FIntPoint(FMath::Max(G.X, G.X1) + 2, FMath::Max(G.Y, G.Y1) + 2));
		if (R.Contains(HoverTile)) { return true; }
	}
	return false;
}

bool FWbTools::OnGuideGhost() const
{
	// n5-first: the Works tool over the guide's ghost (a tile round it counts: a tall ghost puts its roof under the
	// pointer a tile from its footprint), of the same kind
	const FWbGuide& Gd = Game->Chain().Guide();
	if (!Gd.bGhost || !bHover || Gd.bQuiet) { return false; }
	const TArray<FWbWorksKind>& K = Game->Chain().WorksKinds();
	const int32 Kind = Game->Chain().GetWorksKind();
	if (!K.IsValidIndex(Kind) || int32(K[Kind].CoreKind) != Gd.GhostKind) { return false; }
	const FIntRect Near(Gd.GhostTiles.Min - FIntPoint(1, 1), Gd.GhostTiles.Max + FIntPoint(1, 1));
	return Near.Contains(HoverTile);
}

FIntRect FWbTools::WorksTiles() const
{
	// 2a: the works' size turned, round the tile under the pointer (3 x 2 tiles for the sawmill)
	if (OnGuideGhost()) { return Game->Chain().Guide().GhostTiles; }     // n5-first
	const TArray<FWbWorksKind>& K = Game->Chain().WorksKinds();
	const int32 Kind = Game->Chain().GetWorksKind();
	FIntPoint Size = K.IsValidIndex(Kind) ? K[Kind].Size : FIntPoint(3, 2);
	if (WorksTurn & 1) { Size = FIntPoint(Size.Y, Size.X); }
	const FIntPoint Min(HoverTile.X - (Size.X - 1) / 2, HoverTile.Y - (Size.Y - 1) / 2);
	return FIntRect(Min, Min + Size);
}

void FWbTools::Show(const wbg::Cmd& C, const TArray<wbg::PieceRef>& ExtraRed)
{
	wbg::Core& Core = Game->Core();
	// 3b : the land's tint only once the player drags, never under the guide's
	// waiting ghost (no tool in hand)
	Game->GetRail()->bLandTint = Tool != EWbTool::None && (bDragging || Tool == EWbTool::Works);
	if (Tool == EWbTool::Signal || C.kind == wbg::CmdKind::RemoveSignal) { Game->GetRail()->ClearPreview(); ShowSignal(C); return; }     // 1c (and the one Remove on a signal)
	Preview = Core.preview(C);
	if ((C.kind == wbg::CmdKind::PlaceWorks || C.kind == wbg::CmdKind::RemoveWorks) && Game->GetChainDraw())     // 2a: the works' ghost and its reach; the land it would shape
	{
		const bool bPlace = C.kind == wbg::CmdKind::PlaceWorks;
		// removing: the works that will go, in red where it stands (2b: the one Remove shows what it takes)
		const FWbSite* Gone = bPlace ? nullptr : Game->Chain().SiteAt(C.x, C.y);
		FString Name = TEXT("Sawmill");
		if (bPlace) { for (const FWbWorksKind& K : Game->Chain().WorksKinds()) { if (K.CoreKind == C.target) { Name = K.Name; } } }
		else if (Gone) { Name = Gone->Name; }
		if (bPlace) { Game->GetChainDraw()->ShowGhost(true, int32(C.target), WorksTiles(), int32(C.dir), Preview.ok); }
		else if (Gone && Gone->Kind == EWbSiteKind::Works) { Game->GetChainDraw()->ShowGhost(true, Gone->KindId == TEXT("ironworks") ? 4 : 1, Gone->Tiles, Gone->Turn, false); Game->GetChainDraw()->ShowReach(false); }
		else { Game->GetChainDraw()->ShowGhost(false); }
		UpdateHint();
		bHasPreview = true;
		bPreviewOk = Preview.ok;
		Game->GetRail()->ShowPreview(Core, Core.preview_core(), Preview, ExtraRed);
		Tag = bPlace ? Name : FString::Printf(TEXT("Remove %s"), *Name.ToLower());
		return;
	}
	if (Game->GetChainDraw()) { Game->GetChainDraw()->ShowGhost(false); }
	bHasPreview = true;
	bPreviewOk = Preview.ok;
	// Pointing at track that is already there is not a mistake: nothing is shown.
	const bool bQuiet = !bDragging && !Preview.ok && (Preview.key == "nothing_to_build" || Preview.key == "nothing_to_remove");
	if (bQuiet) { Game->GetRail()->ClearPreview(); bHasPreview = false; Tag.Reset(); return; }
	// playtest (2026-11-22): a refused bridge showed nothing on the map (its one red tile lay under a lake's water): draw
	// the row it would span in red, as a refused track drag is drawn
	if (C.kind == wbg::CmdKind::BuildBridge && !Preview.ok)
	{
		TArray<wbg::PieceRef> Row = ExtraRed;
		const int32 Dx = FMath::Sign(C.x1 - C.x), Dy = FMath::Sign(C.y1 - C.y), N = FMath::Max(FMath::Abs(C.x1 - C.x), FMath::Abs(C.y1 - C.y));
		for (int32 k = 0; k <= N && k <= 64; ++k) { wbg::PieceRef P; P.x = C.x + Dx * k; P.y = C.y + Dy * k; P.piece = Dx != 0 ? 0 : 1; Row.Add(P); }
		Game->GetRail()->ShowPreview(Core, Core.preview_core(), Preview, Row);
	}
	else { Game->GetRail()->ShowPreview(Core, Core.preview_core(), Preview, ExtraRed); }
	// 2a: a station being placed shows its reach (the camps and works it would serve lie inside the outline)
	if (AWbChainDraw* Cd = Game->GetChainDraw())
	{
		if (C.kind == wbg::CmdKind::BuildStation && Preview.ok && Tool == EWbTool::Station) { Cd->ShowReach(true, FIntRect(FMath::Min(C.x, C.x1), FMath::Min(C.y, C.y1), FMath::Max(C.x, C.x1) + 1, FMath::Max(C.y, C.y1) + 1)); }
		else { Cd->ShowReach(false); }
	}
	Tag.Reset();
	if (!Preview.ok) { return; }
	// land adjusts (docs/rules/13-land-adjusts.md): the cost says what the land costs too (in goods since 2a)
	// 2a: no money: the tag says what it costs in goods, nothing when it is free (the basics)
	const FString Cost = CostText(Preview);
	const FString Price = Cost;     // empty: the " · " left at the end is taken off below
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
	Tag.RemoveFromEnd(TEXT(" · "));     // 2a: free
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
			// step 3 round 2 (the second tester's moment 5): a click just past a platform's end (the land beside the
			// last tile, under a roof seen from the camera) still takes the station: the nearest one within a tile
			if (!PickStation && !PickDepot)
			{
				for (int32 Dy = -1; Dy <= 1 && !PickStation; ++Dy)
				{
					for (int32 Dx = -1; Dx <= 1 && !PickStation; ++Dx)
					{
						const int32 X = HoverTile.X + Dx, Y = HoverTile.Y + Dy;
						if (X < 0 || Y < 0 || X >= Game->Core().width() || Y >= Game->Core().height()) { continue; }
						PickStation = Game->Core().tile(X, Y).station;
					}
				}
			}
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
		// playtest 2a: what lies under the pointer now, not what Tick saw last frame (a click right after a move
		// picked the station the pointer had just left: two orders for one station)
		PickStation = Game->Hud().SignUnder(Game->Pointer);
		PickDepot = 0;
		if (!PickStation && bHover)
		{
			const wbg::Tile T = Game->Core().tile(HoverTile.X, HoverTile.Y);
			PickStation = T.station;
			PickDepot = T.depot;
		}
		if (PickStation || PickDepot) { Game->AddOrderPicked(PickStation, PickDepot); }
		return;
	}
	if (!bHover || Tool == EWbTool::None) { return; }
	// step 3 round 2 (the newcomer's finding 1): a click on the guide's ghost with its own tool builds exactly the ghost
	// step 3 round 2: the Depot tool on a depot that stands opens it (the guide rings it for its trains; a refusal "A
	// depot is in the way" answered an obvious wish)
	// s3b-game-c1: the Signal tool too (after the signals' helper the guide pins the depot with the waiting copy; a click
	// on it with the Signal tool still in hand was refused "A depot is in the way" for ever)
	if ((Tool == EWbTool::Depot || Tool == EWbTool::Signal) && !bRemove && bHover)
	{
		const wbg::Tile Td = Game->Core().tile(HoverTile.X, HoverTile.Y);
		if (Td.depot) { SetTool(EWbTool::None); Game->OpenPanel(EWbPanel::Depot, Td.depot); return; }
	}
	if (Tool == EWbTool::Works && OnGuideGhost()) { Game->Action(TEXT("ghost_build")); return; }
	// the station, line or depot ghost and the dotted way: a click on them builds them (on release, on the tile pressed);
	// a drag that starts beside them stays the player's own drag
	GhostPress = 0;     // 3b: the tool builds what is dragged, never the whole ghost (was: a click on the ghost built it)
	bDragging = true;
	bCtrlDrag = bCtrl;
	DragStart = HoverTile;
	DragFx = FMath::Clamp(FMath::FloorToInt32(HoverFrac.X * 256.0), 0, 255);
	DragFy = FMath::Clamp(FMath::FloorToInt32(HoverFrac.Y * 256.0), 0, 255);
	DragPoints.Reset();
	DragPoints.Add(HoverPoint);
	DragPiece = 0xFF;
	if (Tool == EWbTool::Signal)     // 1c: the drag's first piece and facing: the click's, or the signal's already there
	{
		wbg::Cmd Click;
		if (Game->Core().signal_click(HoverTile.X, HoverTile.Y, DragFx, DragFy, SignalKind, false, Click)) { DragPiece = Click.piece; DragDir = Click.dir; }
		for (const wbg::SignalAt& S : Game->Core().signals_on(HoverTile.X, HoverTile.Y)) { if (S.piece == DragPiece) { DragDir = S.facing; } }
	}
	bHaveLast = false;
	Tick();
}

void FWbTools::Release()
{
	if (!bDragging) { return; }
	UpdateHover();
	if (GhostPress != 0 && HoverTile == DragStart)
	{
		const int32 Gp = GhostPress;
		GhostPress = 0;
		bDragging = false;
		DragPoints.Reset();
		ClearShown();
		bHaveLast = false;
		Game->Action(Gp == 1 ? FName(TEXT("ghost_build")) : FName(TEXT("hint_build")));
		return;
	}
	GhostPress = 0;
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
		if (LastExec.ok && (C.kind == wbg::CmdKind::PlaceWorks || C.kind == wbg::CmdKind::BuildTunnel))
		{
			// the pointer rests on what was just built: no red "is in the way" until it leaves it (a tall works, seen from
			// the game's camera, puts its roof under the pointer a tile or two from where it was clicked)
			QuietTile = HoverTile;
			const FIntRect Wt = WorksTiles();
			QuietReach = C.kind == wbg::CmdKind::PlaceWorks ? FMath::Max(Wt.Width(), Wt.Height()) / 2 + 1 : 1;
		}     // 2a (playtest finding 7); 2b finding 8: a tunnel too
		// a refusal is remembered for a moment: Ctrl+Z right after it must not undo something else (playtest 2a finding 21)
		RefusedAt = LastExec.ok ? -1e9 : FPlatformTime::Seconds();
		if (LastExec.ok && C.kind == wbg::CmdKind::PlaceSuggested) { PinnedSuggest = FIntPoint(-1, -1); SuggestTile = HoverTile; }     // signals-2: placed
		if (!LastExec.ok) { UE_LOG(LogWb, Display, TEXT("LogWb: tool %s refused: %s"), Name(Tool), UTF8_TO_TCHAR(LastExec.text.c_str())); }
		else if (!CostText(LastExec).IsEmpty())     // 2a: the goods it took; 2b (finding 8): as their pictures
		{
			bool bBack = false;
			const TArray<TPair<FName, int64>> Gs = CostGoods(LastExec, bBack);
			Game->Hud().AddCostFloat(Gs, bBack ? TEXT("+") : TEXT("−"), HitUE);
		}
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
	// step 3 round 2 (the newcomer's finding 2 and section 5): a red drag always says why at the pointer
	if (bHasPreview && (!Preview.ok || !Preview.pieces_refused.empty()) && Preview.text.empty())
	{
		Hint = TEXT("The track cannot go there.");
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
		// playtest (2026-11-22): any other reason said alone read as a refusal over a white ghost ("The water's edge keeps
		// the land from moving."): say the foundation too
		FString Why = UTF8_TO_TCHAR(Preview.text.c_str());
		Why.RemoveFromEnd(TEXT("."));
		Hint = Preview.key == "track_would_move" ? FString(TEXT("Track already here keeps the land from moving: the new piece gets a foundation."))
			: Why + (Tool == EWbTool::Bridge ? TEXT(": the bridge end stands on a foundation.") : TEXT(": a foundation is built there instead."));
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
	case EWbTool::Works:     // 2a; 2b: the works in hand by its name (the sawmill, the ironworks)
	{
		const TArray<FWbWorksKind>& Kinds = Game->Chain().WorksKinds();
		const FString Name = Kinds.IsValidIndex(Game->Chain().GetWorksKind()) ? Kinds[Game->Chain().GetWorksKind()].Name.ToLower() : FString(TEXT("works"));
		Hint = bRemove ? FString(TEXT("Click a works to remove it.")) : FString::Printf(TEXT("Click to place the %s. Z turns it; a station within the light area serves it."), *Name);
		break;
	}
	case EWbTool::Signal:     // 1c
		if (bSuggest)
		{
			if (bHasPreview && !Suggestion.text.empty()) { Hint = UTF8_TO_TCHAR(Suggestion.text.c_str()); bHintIsReason = !Suggestion.known; }
			else { Hint = TEXT("Point at a station, a line or a junction: the helper shows what it would place. Click places it."); }
		}
		else { Hint = bRemove ? TEXT("Click a signal to remove it, or drag along the line.") : TEXT("Click beside the track: the signal is for trains on that side. Click it again to turn it, Ctrl+click changes its kind. Drag to place a row."); }
		break;
	default: Hint = TEXT("Pick a tool in the bar at the top. Right-drag moves the map, the wheel zooms, Q and E turn."); break;
	}
}

const TArray<FWbTools::FOpenEnd>& FWbTools::OpenEnds() const
{
	const wbg::Core& C = Game->Core();
	if (OpenEndsRev == C.revision()) { return OpenEndsV; }
	OpenEndsRev = C.revision();
	OpenEndsV.Reset();
	for (const wbg::StationView& V : C.station_views())
	{
		for (const wbg::PlatformView& P : V.tiles)
		{
			if (!P.end_back && !P.end_front) { continue; }
			for (const int32 S : { -1, 1 })
			{
				const FIntPoint D = P.axis == 0 ? FIntPoint(S, 0) : FIntPoint(0, S);
				const FIntPoint N(P.x + D.X, P.y + D.Y);
				if (N.X < 0 || N.Y < 0 || N.X >= C.width() || N.Y >= C.height()) { continue; }
				const wbg::Tile T = C.tile(N.X, N.Y);
				if (T.station || T.depot || T.house || T.works) { continue; }
				// track there meeting the platform's end (s3c-track: a corner piece counts too; the staircase into the platform
				// was taken for an open end, and every drag near it was pulled onto it)
				const uint8 Meets = D.X < 0 ? uint8((1 << 0) | (1 << 3) | (1 << 5)) : D.X > 0 ? uint8((1 << 0) | (1 << 2) | (1 << 4)) : D.Y < 0 ? uint8((1 << 1) | (1 << 4) | (1 << 5)) : uint8((1 << 1) | (1 << 2) | (1 << 3));
				if (T.pieces & Meets) { continue; }
				bool bHave = false;
				for (const FOpenEnd& E : OpenEndsV) { bHave |= E.Tile == N; }
				if (!bHave) { OpenEndsV.Add({ N, D }); }
			}
		}
	}
	return OpenEndsV;
}

namespace WbJoin
{
	// edges: 0 W (x-1), 1 E (x+1), 2 S (y-1), 3 N (y+1); a piece's two edges (WE, SN, SW, SE, NW, NE)
	static const uint8 PieceEdges[6] = { 0x3, 0xC, 0x5, 0x6, 0x9, 0xA };
	static const FIntPoint EdgeStep[4] = { FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1) };
	static uint8 EdgesOf(uint8 Pieces) { uint8 M = 0; for (int32 P = 0; P < 6; ++P) { if (Pieces & (1 << P)) { M |= PieceEdges[P]; } } return M; }
}

int32 FWbTools::LooseEnds(const wbg::Result& R) const
{
	// the ends of the pieces a command adds that meet nothing: no piece (there or added) on the other side's facing edge,
	// no platform along that way, no depot, bridge end or tunnel mouth
	const wbg::Core& Core = Game->Core();
	if (PlatformRev != Core.revision())
	{
		PlatformRev = Core.revision(); PlatformAxis.Reset();
		for (const wbg::StationView& V : Core.station_views()) { for (const wbg::PlatformView& P : V.tiles) { PlatformAxis.Add(FIntPoint(P.x, P.y), P.axis); } }
	}
	TMap<FIntPoint, uint8> Added;
	for (const wbg::PieceRef& P : R.pieces_added) { Added.FindOrAdd(FIntPoint(P.x, P.y)) |= uint8(1 << P.piece); }
	int32 Loose = 0;
	for (const wbg::PieceRef& P : R.pieces_added)
	{
		for (int32 E = 0; E < 4; ++E)
		{
			if (!(WbJoin::PieceEdges[P.piece] & (1 << E))) { continue; }
			const FIntPoint N = FIntPoint(P.x, P.y) + WbJoin::EdgeStep[E];
			if (N.X < 0 || N.Y < 0 || N.X >= Core.width() || N.Y >= Core.height()) { ++Loose; continue; }
			const wbg::Tile T = Core.tile(N.X, N.Y);
			const uint8 Facing = uint8(1 << (E ^ 1));
			if (WbJoin::EdgesOf(uint8(T.pieces | Added.FindRef(N))) & Facing) { continue; }
			if (const int32* Ax = PlatformAxis.Find(N)) { if ((*Ax == 0) == (E < 2)) { continue; } }
			if (T.depot || T.bridge_head || T.tunnel_mouth) { continue; }
			++Loose;
		}
	}
	return Loose;
}

bool FWbTools::JoinTrack(wbg::Cmd& C, const FIntPoint& S, const FIntPoint& E) const
{
	// s3c-track (the TTD test): dragging track onto or beside track joins them with points wherever the pieces can share
	// the tile; never a piece meeting nothing when the drag ends on or beside track. The drag's own command stands unless
	// another of the same intent leaves fewer loose ends: the other phase of a diagonal, the run a tile shorter or longer
	// at its end, the end pulled onto a platform's open end within a tile, and for a short drag (two tiles at most) one
	// piece on the start or the end tile. Asked of the core (test); kept while the drag and the map stay the same.
	const wbg::Core& Core = Game->Core();
	auto HasTrackNear = [&](const FIntPoint& P)
	{
		for (int32 Dy = -1; Dy <= 1; ++Dy) { for (int32 Dx = -1; Dx <= 1; ++Dx)
		{
			const int32 X = P.X + Dx, Y = P.Y + Dy;
			if (X < 0 || Y < 0 || X >= Core.width() || Y >= Core.height()) { continue; }
			const wbg::Tile T = Core.tile(X, Y);
			if (T.pieces || T.station || T.depot) { return true; }
		} }
		return false;
	};
	if (!HasTrackNear(S) && !HasTrackNear(E)) { return false; }
	const uint64 Key = (uint64(uint16(S.X)) << 48) ^ (uint64(uint16(S.Y)) << 32) ^ (uint64(uint16(E.X)) << 16) ^ uint64(uint16(E.Y)) ^ (uint64(C.piece) << 60);
	if (Key == JoinKey && JoinRev == Core.revision()) { if (bJoinChanged) { C = JoinCmd; } return bJoinChanged; }
	JoinKey = Key; JoinRev = Core.revision(); bJoinChanged = false;
	const wbg::Cmd Base = C;
	// (a candidate keeps to the drag: every piece it adds within the drag's box and a tile round it; a lone piece faces
	// the way the drag goes; moving its start or end costs a little, so the drag's own ends win a tie)
	const FIntRect Box(FMath::Min(S.X, E.X) - 1, FMath::Min(S.Y, E.Y) - 1, FMath::Max(S.X, E.X) + 2, FMath::Max(S.Y, E.Y) + 2);
	const FIntPoint DirD(FMath::Sign(E.X - S.X), FMath::Sign(E.Y - S.Y));
	auto Score = [&](const wbg::Cmd& X, int32& Out) -> bool
	{
		const wbg::Result R = Core.test(X);
		if (!R.ok || R.pieces_added.empty()) { return false; }
		for (const wbg::PieceRef& Pr : R.pieces_added) { if (!Box.Contains(FIntPoint(Pr.x, Pr.y))) { return false; } }
		if (R.pieces_added.size() == 1 && DirD != FIntPoint(0, 0))
		{
			const uint8 Ed = WbJoin::PieceEdges[R.pieces_added[0].piece];
			const bool bFaces = (DirD.X < 0 && (Ed & 0x1)) || (DirD.X > 0 && (Ed & 0x2)) || (DirD.Y < 0 && (Ed & 0x4)) || (DirD.Y > 0 && (Ed & 0x8));
			if (!bFaces) { return false; }
		}
		const int32 Moved = (X.x != Base.x || X.y != Base.y ? 10 : 0) + (X.x1 != Base.x1 || X.y1 != Base.y1 ? 5 : 0);
		Out = LooseEnds(R) * 100 + Moved + int32(R.pieces_added.size());
		return true;
	};
	int32 BaseScore = INT32_MAX;
	const bool bBaseOk = Score(Base, BaseScore);
	TArray<wbg::Cmd> Cands;
	auto Add = [&](const FIntPoint& A, const FIntPoint& B, uint8 Piece) { wbg::Cmd X = Base; X.x = A.X; X.y = A.Y; X.x1 = B.X; X.y1 = B.Y; X.piece = Piece; Cands.Add(X); };
	// the run's ends a tile either way: the start a tile on towards the end (beyond the track pressed on: a passing
	// loop's end, a second platform's), the end a tile short, beyond, or across (onto the track beside it); each with
	// both phases of a diagonal
	const FIntPoint Dir(FMath::Sign(E.X - S.X), FMath::Sign(E.Y - S.Y));
	auto OtherOf = [](uint8 Q) { return uint8(Q == wbg::PieceSE ? wbg::PieceNW : Q == wbg::PieceNW ? wbg::PieceSE : Q == wbg::PieceSW ? wbg::PieceNE : Q == wbg::PieceNE ? wbg::PieceSW : Q); };
	TArray<FIntPoint> Starts = { S }, Ends = { E };
	if (Dir != FIntPoint(0, 0))
	{
		for (const FIntPoint& D : { Dir, FIntPoint(Dir.X, 0), FIntPoint(0, Dir.Y) }) { if (D != FIntPoint(0, 0)) { Starts.AddUnique(S + D); } }
		for (const FIntPoint& D : { Dir, FIntPoint(-Dir.X, -Dir.Y), FIntPoint(Dir.X, 0), FIntPoint(0, Dir.Y), FIntPoint(-Dir.X, 0), FIntPoint(0, -Dir.Y) }) { if (D != FIntPoint(0, 0)) { Ends.AddUnique(E + D); } }
	}
	for (const FOpenEnd& O : OpenEnds())
	{
		// the end pulled onto a platform's open end within a tile (step 3 round 2's join, now one candidate among others)
		if (FMath::Max(FMath::Abs(O.Tile.X - E.X), FMath::Abs(O.Tile.Y - E.Y)) <= 1) { Ends.AddUnique(O.Tile); }
	}
	for (const FIntPoint& A : Starts)
	{
		for (const FIntPoint& B : Ends)
		{
			if (A == B && (A != S || B != E)) { continue; }
			if (A == S && B == E) { if (Base.piece >= wbg::PieceSW) { Add(S, E, OtherOf(Base.piece)); } continue; }
			const uint8 Q = Core.drag_piece(A.X, A.Y, DragFx, DragFy, B.X, B.Y);
			Add(A, B, Q);
			if (Q >= wbg::PieceSW) { Add(A, B, OtherOf(Q)); }
			// a short step (two tiles at most) may be a corner pair even where the drag reads straight: a passing loop's
			// end steps one row across onto the line beside it
			if (FMath::Max(FMath::Abs(B.X - A.X), FMath::Abs(B.Y - A.Y)) <= 2 && A != B) { for (uint8 Cq = wbg::PieceSW; Cq <= wbg::PieceNE; ++Cq) { if (Cq != Q && Cq != OtherOf(Q)) { Add(A, B, Cq); } } }
		}
	}
	// a short drag: one piece on the start tile or on the end tile, of any of the six
	if (FMath::Max(FMath::Abs(E.X - S.X), FMath::Abs(E.Y - S.Y)) <= 2)
	{
		for (uint8 Q = 0; Q < 6; ++Q) { Add(S, S, Q); if (E != S) { Add(E, E, Q); } }
	}
	int32 Best = bBaseOk ? BaseScore : INT32_MAX;
	const int32 BaseLoose = bBaseOk ? BaseScore / 100 : INT32_MAX;
	for (const wbg::Cmd& X : Cands)
	{
		int32 Sc = 0;
		if (!Score(X, Sc)) { continue; }
		// only fewer loose ends wins over the drag's own command (a piece more or less alone never does); when the drag's
		// own is refused, only a clean join (no loose end) stands in for it: else its refusal and reason show
		if (!bBaseOk && Sc / 100 > 0) { continue; }
		if (Sc / 100 < BaseLoose && Sc < Best) { Best = Sc; JoinCmd = X; bJoinChanged = true; }
	}
	if (bJoinChanged) { C = JoinCmd; }
	return bJoinChanged;
}
