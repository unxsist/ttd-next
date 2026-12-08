// n5-first (2026-11-23 evening): the first chain led by the hand, and trains that say when they cannot do their job.
//
// the player's first game of the age: two camp stations, a train of log wagons between them, no sawmill. The train loaded
// 80 logs and carried them for ever; nothing said why or what to do. Here:
//   - every train's trouble (FWbTrainTrouble): goods aboard (or that it loads) that no station on its orders takes,
//     nothing on its route its wagons carry, no route; a round icon in the tray while it lasts, its cure on a click
//     (docs/rules/21-trains-that-cannot-work.md);
//   - the first chain as links (camp, station, train, station, sawmill, timber) for the goal card, the present step
//     whatever order things were built in, a ghost of the sawmill where it fits; the step never goes quiet until the
//     first timber is in the stock.
// The interface draws it (Ui/WbFirst.cpp). Nothing here changes the game's state but through the player's own
// commands (a click on the ghost is the Works tool's click).
#include "WbChain.h"
#include "Ui/WbHud.h"     // step 3 round 2: the turn's nearest new pit (guide_go)
#include "WbCamera.h"
#include "WbChainDraw.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTools.h"
#include "WbTrains.h"
#include "WbTune.h"

/** What the first chain's fill remembers between frames. */
struct FWbFirstState
{
	FVector2D HintA = FVector2D::ZeroVector, HintB = FVector2D::ZeroVector;     // round 3: the ends the dotted way joins
	bool bFastSeen = false;                 // step 3 round 2 (finding 10): Fast was on once in this game: its glow is not shown again
	TMap<uint32, uint8> KindWas;            // train -> the trouble's kind last frame
	TMap<uint32, double> Since;             // train -> since when it holds
	TMap<uint32, uint32> NewsOf;            // train -> the news id told for it
	// the ghost's site, found again only when the map changed or what it is for changed
	uint64 GhostKey = ~0ull;
	uint64 GhostRev = ~0ull;
	double GhostAt = -1e9;
	bool bGhostOk = false;
	int32 Gx = 0, Gy = 0, Gt = 0;
	FIntRect GTiles;
	uint32 CuredTrain = 0;                  // the last train whose trouble was cured (a "start it" step follows)
	// round 2: the first line as a plan (station by the camp, the line, the sawmill's station, the sawmill, the depot)
	struct FPlan
	{
		bool bOk = false;
		int32 Axis = 0;                     // 0: the line runs W-E, 1: S-N
		FIntRect A, B;                      // the two stations' platforms (Max exclusive)
		FIntPoint L0 = FIntPoint(-1, -1), L1 = FIntPoint(-1, -1);    // the line's first and last tile between them
		FIntRect Works; int32 WorksX = 0, WorksY = 0, WorksTurn = 0;
		FIntPoint Depot = FIntPoint(-1, -1); int32 DepotExit = 3;
	} Plan;
	uint64 PlanKey = ~0ull, PlanRev = ~0ull;
	TMap<uint64, FPlan> Plans;              // step 3: the plans found, by source and station, until the map changes
	uint64 PlansRev = ~0ull;
	double PlanAt = -1e9;
	// the other searches, cached the same way (key, revision)
	uint64 StationKey = ~0ull, StationRev = ~0ull; bool bStationOk = false; FIntRect StationTiles; int32 StationAxis = 0;
	uint64 DepotKey = ~0ull, DepotRev = ~0ull; bool bDepotOk = false; FIntPoint DepotAt; int32 DepotExitAt = 3;
	uint64 LinkRev = ~0ull; uint64 LinkKey = ~0ull; bool bLinked = false;
	uint64 HintKey = ~0ull, HintRev = ~0ull; TArray<wbg::Cmd> HintCmds;
	uint32 LostTrain = 0; bool bLostShown = false; double LostFlipAt = 0.0;     // s3b-game-c: a lost train's lead held (no blinking)
	uint64 CoalWayKey = ~0ull, CoalWayRev = ~0ull; TArray<wbg::Cmd> CoalWay;     // 3b: the steelworks' own coal line's way     // step 3 round 2: the dotted way's pieces
};

class FWbFirstImpl
{
public:
	static FVector TileWorld(const UWbGame* G, double X, double Y)
	{
		const double Z = G->GetLand() ? G->GetLand()->SurfaceLevel(X, Y) : 0.0;
		return Wb::ToUE(X, Y, Z);
	}

	/** A station's platform tiles as a rectangle (Max exclusive). */
	static bool StationRect(const wbg::Core& C, uint32 Station, FIntRect& Out)
	{
		const wbg::StationView V = C.station_view(Station);
		if (!V.id || V.tiles.empty()) { return false; }
		FIntPoint Lo(INT32_MAX, INT32_MAX), Hi(INT32_MIN, INT32_MIN);
		for (const wbg::PlatformView& P : V.tiles) { Lo = FIntPoint(FMath::Min(Lo.X, P.x), FMath::Min(Lo.Y, P.y)); Hi = FIntPoint(FMath::Max(Hi.X, P.x), FMath::Max(Hi.Y, P.y)); }
		Out = FIntRect(Lo, Hi + FIntPoint(1, 1));
		return true;
	}

	/** The larger of the x and y gaps between two rectangles (0 when they touch or overlap). */
	static int32 Gap(const FIntRect& A, const FIntRect& B)
	{
		const int32 Dx = FMath::Max3(0, B.Min.X - (A.Max.X - 1), A.Min.X - (B.Max.X - 1));
		const int32 Dy = FMath::Max3(0, B.Min.Y - (A.Max.Y - 1), A.Min.Y - (B.Max.Y - 1));
		return FMath::Max(Dx, Dy);
	}

	/** A place for a works of a kind: beside Station (within its reach), or when Station is 0, some way off from Near
	 *  (where a line from a camp could run to it), never within a camp's or pit's reach of any station it would get.
	 *  Asked of the core (test), nearest first. */
	static bool FindWorksSite(UWbGame* G, const FWbChain& Ch, uint32 Station, const FIntRect& Near, const FWbWorksKind& K, int32& OutX, int32& OutY, int32& OutTurn, FIntRect& OutTiles, int32 OnlyTurn = -1)
	{
		const wbg::Core& C = G->Core();
		const int32 Reach = wbg::Core::reach();
		FIntRect Sr = Near;
		if (Station && !StationRect(C, Station, Sr)) { return false; }
		// sources on the map: a works within this many tiles of one would share its station with it (it loads there and
		// never unloads: rule 16, goods never go back where they came from)
		TArray<FIntRect> Sources;
		for (const FWbSite& S : Ch.Sites()) { if (S.Kind == EWbSiteKind::Source) { Sources.Add(S.Tiles); } }
		struct FCand { int32 X, Y, Turn, Score; };
		TArray<FCand> Cands;
		const FIntPoint Mid((Sr.Min.X + Sr.Max.X) / 2, (Sr.Min.Y + Sr.Max.Y) / 2);
		for (int32 Turn = 0; Turn < 2; ++Turn)
		{
			if (OnlyTurn >= 0 && Turn != OnlyTurn) { continue; }     // s3c-c: only the way the Works tool in hand will build it
			const FIntPoint Size = Turn ? FIntPoint(K.Size.Y, K.Size.X) : K.Size;
			const int32 Span = Station ? Reach + FMath::Max(Size.X, Size.Y) + 1 : 18;
			for (int32 Dy = -Span; Dy <= Span; ++Dy)
			{
				for (int32 Dx = -Span; Dx <= Span; ++Dx)
				{
					const FIntPoint Mn(Mid.X + Dx, Mid.Y + Dy);
					const FIntRect Fp(Mn, Mn + Size);
					const int32 Gp = Gap(Fp, Sr);
					int32 Score = 0;
					if (Station)
					{
						if (Gp > Reach || Gp < 2) { continue; }     // within reach, a tile clear of the platforms (and their track)
						Score = Gp * 10 + (Turn ? 1 : 0);
					}
					else
					{
						if (Gp < 9 || Gp > 16) { continue; }       // a short line off: room for its own station
						Score = FMath::Abs(Gp - 12) * 10 + (Turn ? 1 : 0);
					}
					// a new line's works: clear of every source, so its own station never loads goods there (beside a station
					// that stands, the station's reach is what it is already)
					bool bNearSource = false;
					if (!Station) { for (const FIntRect& Sc : Sources) { if (Gap(Fp, Sc) <= 2 * Reach + 2) { bNearSource = true; break; } } }
					if (bNearSource) { continue; }
					Cands.Add({ Mn.X, Mn.Y, Turn, Score });
				}
			}
		}
		Cands.Sort([](const FCand& A, const FCand& B) { return A.Score != B.Score ? A.Score < B.Score : A.Y != B.Y ? A.Y < B.Y : A.X < B.X; });
		const int32 MaxTests = FMath::Max(16, FMath::RoundToInt(FWbTune::Get().F(TEXT("first.ghost_tests"), 160.0f)));
		for (int32 i = 0; i < Cands.Num() && i < MaxTests; ++i)
		{
			wbg::Cmd Cm; Cm.kind = wbg::CmdKind::PlaceWorks; Cm.x = Cands[i].X; Cm.y = Cands[i].Y; Cm.dir = uint8(Cands[i].Turn); Cm.target = K.CoreKind;
			const wbg::Result Rt = C.test(Cm);
			if (!Rt.ok && Rt.missing.empty()) { continue; }     // step 3: a works the stock cannot pay yet (the steelworks' bricks) still stands as a ghost
			const FIntPoint Size = Cands[i].Turn ? FIntPoint(K.Size.Y, K.Size.X) : K.Size;
			OutX = Cands[i].X; OutY = Cands[i].Y; OutTurn = Cands[i].Turn;
			OutTiles = FIntRect(FIntPoint(OutX, OutY), FIntPoint(OutX, OutY) + Size);
			return true;
		}
		return false;
	}

	// ---- round 2: the first line as a plan, stations and depots where they fit, whether two stations are joined ----
	static bool FreeTile(const wbg::Core& C, int32 X, int32 Y)
	{
		if (X < 2 || Y < 2 || X >= C.width() - 2 || Y >= C.height() - 2) { return false; }
		const wbg::Tile T = C.tile(X, Y);
		return !T.water && !T.taken() && !T.pieces && !T.station && !T.depot && !T.bridge_head && !T.tunnel_mouth;
	}
	static FIntPoint P(int32 Axis, int32 U, int32 V) { return Axis == 0 ? FIntPoint(U, V) : FIntPoint(V, U); }
	static FIntRect R(int32 Axis, int32 U0, int32 U1, int32 V0, int32 V1)     // inclusive bounds in (u, v): a rectangle in tiles
	{
		const FIntPoint A = P(Axis, U0, V0), B = P(Axis, U1, V1);
		return FIntRect(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y), FMath::Max(A.X, B.X) + 1, FMath::Max(A.Y, B.Y) + 1);
	}
	static wbg::Cmd StationCmd(const FIntRect& T, int32 Axis)
	{
		wbg::Cmd S; S.kind = wbg::CmdKind::BuildStation; S.x = T.Min.X; S.y = T.Min.Y; S.x1 = T.Max.X - 1; S.y1 = T.Max.Y - 1; S.dir = uint8(Axis);
		return S;
	}
	static wbg::Cmd TrackCmd(FIntPoint A, FIntPoint B, int32 Axis)
	{
		wbg::Cmd T; T.kind = wbg::CmdKind::BuildTrack; T.x = A.X; T.y = A.Y; T.x1 = B.X; T.y1 = B.Y; T.piece = Axis == 0 ? wbg::PieceWE : wbg::PieceSN;
		return T;
	}
	/** Step 3 round 2 (the newcomer's finding 2): a way of straight runs and curves from the tile beyond one platform end
	 *  (A, leaving along axis Aa away from its station: DirA) to the tile beyond another (B, Ab, DirB): an L when the axes
	 *  differ, a Z when they are the same; each piece asked of the core as the map is. False: no such way. */
	static bool PathCmds(const wbg::Core& C, FIntPoint A, int32 Aa, int32 DirA, FIntPoint B, int32 Ab, int32 DirB, TArray<wbg::Cmd>& Out)
	{
		Out.Reset();
		auto Curve = [](FIntPoint In, FIntPoint OutD) -> uint8
		{
			// enters against its motion, leaves along the new one: W 1 E 2 S 4 N 8 as bits, then the piece of the pair
			const int32 Entry = In.X > 0 ? 1 : In.X < 0 ? 2 : In.Y > 0 ? 4 : 8;
			const int32 Exit = OutD.X > 0 ? 2 : OutD.X < 0 ? 1 : OutD.Y > 0 ? 8 : 4;
			const int32 M = Entry | Exit;
			return uint8(M == (4 | 1) ? wbg::PieceSW : M == (4 | 2) ? wbg::PieceSE : M == (8 | 1) ? wbg::PieceNW : wbg::PieceNE);
		};
		auto Run = [&](FIntPoint P0, FIntPoint P1, int32 Axis) { Out.Add(TrackCmd(P0, P1, Axis)); };
		auto Step = [](int32 Axis, int32 D) { return Axis == 0 ? FIntPoint(D, 0) : FIntPoint(0, D); };
		auto Along = [](FIntPoint P, int32 Axis) { return Axis == 0 ? P.X : P.Y; };
		if (Aa != Ab)
		{
			const FIntPoint Cn = Aa == 0 ? FIntPoint(B.X, A.Y) : FIntPoint(A.X, B.Y);
			const int32 L1 = Along(Cn, Aa) - Along(A, Aa), L2 = Along(Cn, Ab) - Along(B, Ab);
			if (L1 * DirA < 0 || L2 * DirB < 0 || L1 == 0 || L2 == 0) { return false; }
			const FIntPoint D1 = Step(Aa, L1 > 0 ? 1 : -1), D2 = Step(Ab, L2 > 0 ? -1 : 1);     // the motion along each leg
			Run(A, Cn - D1, Aa);
			wbg::Cmd K; K.kind = wbg::CmdKind::BuildTrack; K.x = K.x1 = Cn.X; K.y = K.y1 = Cn.Y; K.piece = Curve(D1, D2); Out.Add(K);
			Run(Cn + D2, B, Ab);
		}
		else
		{
			const int32 Ax = Aa, Cross = 1 - Aa;
			const int32 La = Along(B, Ax) - Along(A, Ax), Lc = Along(B, Cross) - Along(A, Cross);
			if (La * DirA <= 0 || -La * DirB <= 0 || FMath::Abs(La) < 3 || Lc == 0) { return false; }
			const int32 Mid = Along(A, Ax) + La / 2;
			const FIntPoint C1 = Ax == 0 ? FIntPoint(Mid, A.Y) : FIntPoint(A.X, Mid), C2 = Ax == 0 ? FIntPoint(Mid, B.Y) : FIntPoint(B.X, Mid);
			const FIntPoint D1 = Step(Ax, La > 0 ? 1 : -1), Dc = Step(Cross, Lc > 0 ? 1 : -1);
			Run(A, C1 - D1, Ax);
			wbg::Cmd K1; K1.kind = wbg::CmdKind::BuildTrack; K1.x = K1.x1 = C1.X; K1.y = K1.y1 = C1.Y; K1.piece = Curve(D1, Dc); Out.Add(K1);
			if (FMath::Abs(Lc) > 1) { Run(C1 + Dc, C2 - Dc, Cross); }
			wbg::Cmd K2; K2.kind = wbg::CmdKind::BuildTrack; K2.x = K2.x1 = C2.X; K2.y = K2.y1 = C2.Y; K2.piece = Curve(Dc, D1); Out.Add(K2);
			Run(C2 + D1, B, Ax);
		}
		for (const wbg::Cmd& X : Out) { if (!C.test(X).ok) { Out.Reset(); return false; } }
		return Out.Num() > 0;
	}

	static wbg::Cmd DepotCmd(FIntPoint At, int32 Exit) { wbg::Cmd D; D.kind = wbg::CmdKind::BuildDepot; D.x = At.X; D.y = At.Y; D.dir = uint8(Exit); return D; }
	/** The exit edge of a depot at Across (the v of the depot) beside a line at V: towards the line. */
	static int32 ExitTowards(int32 Axis, int32 DepotV, int32 LineV) { return Axis == 0 ? (DepotV < LineV ? 3 : 2) : (DepotV < LineV ? 1 : 0); }

	/** The first line from a camp: station A beside the camp (or the station that stands there: FixedA), a straight line
	 *  of 9 to 15 tiles along A's axis, station B at its end (reaching no source), a sawmill beside B, a depot beside the
	 *  line. Every part asked of the core (test) as the map is now; the first that fits, in a fixed order. */
	static bool PlanLine(const UWbGame* G, const FWbChain& Ch, const FIntRect& Camp, const FIntRect* FixedA, int32 FixedAxis, const FWbWorksKind& Saw, FWbFirstState::FPlan& Out)
	{
		const wbg::Core& C = G->Core();
		const int32 Reach = wbg::Core::reach();
		TArray<FIntRect> Sources;
		for (const FWbSite& S : Ch.Sites()) { if (S.Kind == EWbSiteKind::Source) { Sources.Add(S.Tiles); } }
		auto Ok = [&C](const wbg::Cmd& X) { return C.test(X).ok; };
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			if (FixedA && Axis != FixedAxis) { continue; }
			// the camp in (u, v)
			const int32 Cu0 = Axis == 0 ? Camp.Min.X : Camp.Min.Y, Cu1 = (Axis == 0 ? Camp.Max.X : Camp.Max.Y) - 1;
			const int32 Cv0 = Axis == 0 ? Camp.Min.Y : Camp.Min.X, Cv1 = (Axis == 0 ? Camp.Max.Y : Camp.Max.X) - 1;
			TArray<int32> Vs, Us;
			if (FixedA)
			{
				Vs.Add(Axis == 0 ? FixedA->Min.Y : FixedA->Min.X);
				Us.Add(Axis == 0 ? FixedA->Min.X : FixedA->Min.Y);
				if ((Axis == 0 ? FixedA->Width() : FixedA->Height()) != 4) { /* a longer or shorter station: its own length */ }
			}
			else { Vs = { Cv0 - 1, Cv1 + 1, Cv0 - 2, Cv1 + 2 }; Us = { Cu0 - 1, Cu0 - 2, Cu0, Cu0 - 3 }; }
			const int32 Len = FixedA ? (Axis == 0 ? FixedA->Width() : FixedA->Height()) : 4;
			for (int32 V : Vs)
			{
				for (int32 U0 : Us)
				{
					const int32 U1 = U0 + Len - 1;
					if (!FixedA)
					{
						bool bFree = true;
						for (int32 U = U0; U <= U1 && bFree; ++U) { const FIntPoint T = P(Axis, U, V); bFree = FreeTile(C, T.X, T.Y); }
						if (!bFree || !Ok(StationCmd(R(Axis, U0, U1, V, V), Axis))) { continue; }
					}
					for (int32 Dir : { 1, -1 })
					{
						for (int32 L : { 11, 9, 13, 15 })
						{
							const int32 La = Dir > 0 ? U1 + 1 : U0 - 1, Lb = Dir > 0 ? U1 + L : U0 - L;
							const int32 Bu0 = Dir > 0 ? Lb + 1 : Lb - 4, Bu1 = Bu0 + 3;
							bool bFree = true;
							// step 3: from a station that stands on a line (the ironworks' through-station), the new line may run
							// on over the old line's plain track (a junction, as in TTD); the core's test of the drag decides
							// (only along its own direction: never across another line, which would make a flat crossing)
							auto LineTile = [&C, FixedA, Axis](const FIntPoint& T)
							{
								if (FreeTile(C, T.X, T.Y)) { return true; }
								if (!FixedA) { return false; }
								const wbg::Tile Tt = C.tile(T.X, T.Y);
								const uint8 Along = uint8(1u << (Axis == 0 ? wbg::PieceWE : wbg::PieceSN));
								return Tt.pieces == Along && !Tt.station && !Tt.depot && !Tt.bridge_head && !Tt.tunnel_mouth && !Tt.works && !Tt.house;
							};
							for (int32 U = FMath::Min(La, Lb); U <= FMath::Max(La, Lb) && bFree; ++U) { const FIntPoint T = P(Axis, U, V); bFree = LineTile(T); }
							for (int32 U = Bu0; U <= Bu1 && bFree; ++U) { const FIntPoint T = P(Axis, U, V); bFree = FreeTile(C, T.X, T.Y); }
							if (!bFree) { continue; }
							const FIntRect Br = R(Axis, Bu0, Bu1, V, V);
							bool bNear = false;
							for (const FIntRect& Sc : Sources) { if (Gap(Br, Sc) <= Reach + 1) { bNear = true; } }
							if (bNear) { continue; }
							if (!Ok(StationCmd(Br, Axis)) || !Ok(TrackCmd(P(Axis, La, V), P(Axis, Lb, V), Axis))) { continue; }
							// the sawmill beside B (two rows across, three along), clear of B's platform by a row
							bool bWorks = false; FWbFirstState::FPlan Pl;
							for (int32 Side : { 1, -1 })
							{
								for (int32 Wu : { Bu0, Bu0 + 1 })
								{
									if (bWorks) { break; }
									// step 3: by the kind's size (the sawmill 3 x 2, the brickworks 3 x 3)
									const int32 Sa = FMath::Max(1, Saw.Size.X), Sc = FMath::Max(1, Saw.Size.Y);
									const int32 Wv0 = Side > 0 ? V + 1 : V - Sc;
									const FIntRect Wr = R(Axis, Wu, Wu + Sa - 1, Wv0, Wv0 + Sc - 1);
									bool bWf = true;
									for (int32 Y = Wr.Min.Y; Y < Wr.Max.Y && bWf; ++Y) { for (int32 X = Wr.Min.X; X < Wr.Max.X && bWf; ++X) { bWf = FreeTile(C, X, Y); } }
									if (!bWf) { continue; }
									wbg::Cmd W; W.kind = wbg::CmdKind::PlaceWorks; W.x = Wr.Min.X; W.y = Wr.Min.Y; W.dir = uint8(Axis == 0 ? 0 : 1); W.target = Saw.CoreKind;
									if (!Ok(W)) { continue; }
									// the depot on the other side of the line, near A
									FIntPoint Dp(-1, -1); int32 De = 3;
									const int32 Dv = V - Side;
									for (int32 K = 2; K < L - 1 && Dp.X < 0; ++K)
									{
										const int32 Du = Dir > 0 ? La + K : La - K;
										const FIntPoint T = P(Axis, Du, Dv);
										if (!FreeTile(C, T.X, T.Y) || Camp.Contains(T)) { continue; }
										if (Ok(DepotCmd(T, ExitTowards(Axis, Dv, V)))) { Dp = T; De = ExitTowards(Axis, Dv, V); }
									}
									if (Dp.X < 0) { continue; }
									bWorks = true;
									Pl.bOk = true; Pl.Axis = Axis; Pl.A = R(Axis, U0, U1, V, V); Pl.B = Br;
									Pl.L0 = P(Axis, La, V); Pl.L1 = P(Axis, Lb, V);
									Pl.Works = Wr; Pl.WorksX = W.x; Pl.WorksY = W.y; Pl.WorksTurn = W.dir;
									Pl.Depot = Dp; Pl.DepotExit = De;
								}
							}
							if (bWorks) { Out = Pl; return true; }
						}
					}
				}
			}
		}
		Out = FWbFirstState::FPlan();
		return false;
	}

	/** A station of four tiles within reach of a works (not reaching any source), in line with Along when it can be
	 *  (the camp's station: then the line between them is straight). */
	static bool StationBeside(const UWbGame* G, const FWbChain& Ch, const FIntRect& Works, const FIntRect* Along, int32 AlongAxis, FIntRect& Out, int32& OutAxis)
	{
		const wbg::Core& C = G->Core();
		const int32 Reach = wbg::Core::reach();
		TArray<FIntRect> Sources;
		for (const FWbSite& S : Ch.Sites()) { if (S.Kind == EWbSiteKind::Source) { Sources.Add(S.Tiles); } }
		int32 Best = INT32_MAX;
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			for (int32 Y = Works.Min.Y - Reach - 4; Y <= Works.Max.Y + Reach; ++Y)
			{
				for (int32 X = Works.Min.X - Reach - 4; X <= Works.Max.X + Reach; ++X)
				{
					const FIntRect St = Axis == 0 ? FIntRect(X, Y, X + 4, Y + 1) : FIntRect(X, Y, X + 1, Y + 4);
					const int32 Gp = Gap(St, Works);
					if (Gp < 1 || Gp > Reach) { continue; }
					bool bFree = true;
					for (int32 Ty = St.Min.Y; Ty < St.Max.Y && bFree; ++Ty) { for (int32 Tx = St.Min.X; Tx < St.Max.X && bFree; ++Tx) { bFree = FreeTile(C, Tx, Ty); } }
					if (!bFree) { continue; }
					bool bNear = false;
					for (const FIntRect& Sc : Sources) { if (Gap(St, Sc) <= Reach) { bNear = true; } }
					if (bNear) { continue; }
					int32 Score = Gp * 4 + Axis;
					if (Along)
					{
						// in line with the camp's station: the same row (or column) and the same axis first
						const bool bSame = Axis == AlongAxis && (Axis == 0 ? St.Min.Y == Along->Min.Y : St.Min.X == Along->Min.X);
						Score += bSame ? 0 : 1000;
						Score += Gap(St, *Along) / 4;
					}
					if (Score >= Best) { continue; }
					if (!C.test(StationCmd(St, Axis)).ok) { continue; }
					Best = Score; Out = St; OutAxis = Axis;
				}
			}
		}
		return Best != INT32_MAX;
	}

	/** A station by a camp (four tiles, either axis), within its reach. */
	static bool StationByCamp(const UWbGame* G, const FIntRect& Camp, FIntRect& Out, int32& OutAxis, const FVector2D* Toward = nullptr)
	{
		const wbg::Core& C = G->Core();
		const int32 Reach = wbg::Core::reach();
		int32 Best = INT32_MAX;
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			for (int32 Y = Camp.Min.Y - Reach - 4; Y <= Camp.Max.Y + Reach; ++Y)
			{
				for (int32 X = Camp.Min.X - Reach - 4; X <= Camp.Max.X + Reach; ++X)
				{
					const FIntRect St = Axis == 0 ? FIntRect(X, Y, X + 4, Y + 1) : FIntRect(X, Y, X + 1, Y + 4);
					const int32 Gp = Gap(St, Camp);
					if (Gp < 1 || Gp > Reach) { continue; }
					// 3b: on the side toward where its line goes (the map's sawmill), when that is known
					int32 Score = Gp * 4 + Axis + (Toward ? int32(FVector2D::Distance(FVector2D((St.Min.X + St.Max.X) * 0.5, (St.Min.Y + St.Max.Y) * 0.5), *Toward) * 2.0) : 0);
					// s3b-game-c (the blind tester: the ghost touched the sawmill and the drags along it hit "A works is in the
					// way"): a tile of air between the platform and any works where the land allows
					if (Score >= Best) { continue; }
					{
						bool bTouch = false;
						for (int32 Ty = St.Min.Y - 1; Ty <= St.Max.Y && !bTouch; ++Ty) { for (int32 Tx = St.Min.X - 1; Tx <= St.Max.X && !bTouch; ++Tx) { bTouch = Tx >= 0 && Ty >= 0 && Tx < C.width() && Ty < C.height() && C.tile(Tx, Ty).works != 0; } }
						if (bTouch) { Score += 40; }
					}
					if (Score >= Best) { continue; }
					bool bFree = true;
					for (int32 Ty = St.Min.Y; Ty < St.Max.Y && bFree; ++Ty) { for (int32 Tx = St.Min.X; Tx < St.Max.X && bFree; ++Tx) { bFree = FreeTile(C, Tx, Ty); } }
					if (!bFree || !C.test(StationCmd(St, Axis)).ok) { continue; }
					Best = Score; Out = St; OutAxis = Axis;
				}
			}
		}
		return Best != INT32_MAX;
	}

	/** Round 3: the way between two platform ends when an L or a Z does not fit (the steel chain's iron line among the
	 *  first age's lines): a breadth-first search over free tiles, straight pieces and quarter curves, each piece asked
	 *  of the core; at most MaxNodes tiles looked at, inside the two ends' box widened by 10. Single-tile commands. */
	static bool SearchCmds(const wbg::Core& C, FIntPoint A, int32 Aa, int32 DirA, FIntPoint B, int32 Ab, int32 DirB, TArray<wbg::Cmd>& Out)
	{
		Out.Reset();
		static const FIntPoint Dirs[4] = { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) };     // E W N S (y north)
		auto DirIx = [](FIntPoint D) { return D.X > 0 ? 0 : D.X < 0 ? 1 : D.Y > 0 ? 2 : 3; };
		// the piece for entering moving In and leaving moving OutD (edge bits W 1 E 2 S 4 N 8)
		auto PieceOf = [](FIntPoint In, FIntPoint OutD) -> uint8
		{
			const int32 Entry = In.X > 0 ? 1 : In.X < 0 ? 2 : In.Y > 0 ? 4 : 8;
			const int32 Exit = OutD.X > 0 ? 2 : OutD.X < 0 ? 1 : OutD.Y > 0 ? 8 : 4;
			const int32 M = Entry | Exit;
			return uint8(M == 3 ? wbg::PieceWE : M == 12 ? wbg::PieceSN : M == (4 | 1) ? wbg::PieceSW : M == (4 | 2) ? wbg::PieceSE : M == (8 | 1) ? wbg::PieceNW : wbg::PieceNE);
		};
		const FIntPoint H0 = Aa == 0 ? FIntPoint(DirA, 0) : FIntPoint(0, DirA);
		const FIntPoint HB = Ab == 0 ? FIntPoint(-DirB, 0) : FIntPoint(0, -DirB);     // into platform B
		const FIntRect Box(FIntPoint(FMath::Min(A.X, B.X) - 10, FMath::Min(A.Y, B.Y) - 10), FIntPoint(FMath::Max(A.X, B.X) + 11, FMath::Max(A.Y, B.Y) + 11));
		if (Box.Width() > 90 || Box.Height() > 90) { return false; }
		const int32 W = Box.Width(), Hh = Box.Height();
		auto Key = [&](FIntPoint P, int32 D) { return ((P.Y - Box.Min.Y) * W + (P.X - Box.Min.X)) * 4 + D; };
		TArray<int32> Prev; Prev.Init(-2, W * Hh * 4);
		TArray<uint8> PieceAt; PieceAt.Init(0xFF, W * Hh * 4);
		TArray<int32> Queue;
		const int32 K0 = Key(A, DirIx(H0));
		Prev[K0] = -1;
		Queue.Add(K0);
		int32 Found = -1, Head = 0, Looked = 0;
		uint8 FinalPc = 0xFF;
		while (Head < Queue.Num() && Found < 0 && Looked < 4000)
		{
			const int32 K = Queue[Head++];
			++Looked;
			const int32 Cell = K / 4, Dk = K % 4;
			const FIntPoint P(Box.Min.X + Cell % W, Box.Min.Y + Cell / W);
			if (!FreeTile(C, P.X, P.Y) && P != A && P != B) { continue; }
			for (int32 Turn = 0; Turn < 3; ++Turn)
			{
				const FIntPoint In = Dirs[Dk];
				const FIntPoint OutD = Turn == 0 ? In : Turn == 1 ? FIntPoint(-In.Y, In.X) : FIntPoint(In.Y, -In.X);
				const uint8 Pc = PieceOf(In, OutD);
				wbg::Cmd T; T.kind = wbg::CmdKind::BuildTrack; T.x = P.X; T.y = P.Y; T.x1 = P.X; T.y1 = P.Y; T.piece = Pc;
				if (!C.test(T).ok) { continue; }
				if (P == B) { if (OutD == HB) { FinalPc = Pc; Found = K; break; } continue; }
				const FIntPoint N = P + OutD;
				if (!Box.Contains(N)) { continue; }
				const int32 Kn = Key(N, DirIx(OutD));
				if (Prev[Kn] != -2) { continue; }
				Prev[Kn] = K;
				PieceAt[Kn] = Pc;     // the piece laid on P to reach this state
				Queue.Add(Kn);
			}
		}
		if (Found < 0) { return false; }
		// walk back: each state's piece is the one laid on its predecessor tile
		TArray<wbg::Cmd> Rev;
		{
			wbg::Cmd T; const int32 Cell = Found / 4; T.kind = wbg::CmdKind::BuildTrack; T.x = T.x1 = Box.Min.X + Cell % W; T.y = T.y1 = Box.Min.Y + Cell / W; T.piece = FinalPc;
			Rev.Add(T);
		}
		for (int32 K = Found; Prev[K] >= 0; K = Prev[K])
		{
			const int32 Pk = Prev[K], Cell = Pk / 4;
			wbg::Cmd T; T.kind = wbg::CmdKind::BuildTrack; T.x = T.x1 = Box.Min.X + Cell % W; T.y = T.y1 = Box.Min.Y + Cell / W; T.piece = PieceAt[K];
			Rev.Add(T);
		}
		for (int32 i = Rev.Num() - 1; i >= 0; --i) { Out.Add(Rev[i]); }
		return Out.Num() > 0;
	}

	/** 3b: the way between two stations' platform ends: every pair of ends nearest first, an L or Z, else a searched way. */
	static bool WayBetween(const wbg::Core& C, uint32 StA, uint32 StB, TArray<wbg::Cmd>& Out)
	{
		Out.Reset();
		FIntRect Ra, Rb;
		if (!StationRect(C, StA, Ra) || !StationRect(C, StB, Rb)) { return false; }
		int32 Aa = 0, Ab = 0;
		{ const wbg::StationView V = C.station_view(StA); Aa = V.tiles.empty() ? 0 : V.tiles[0].axis; }
		{ const wbg::StationView V = C.station_view(StB); Ab = V.tiles.empty() ? 0 : V.tiles[0].axis; }
		auto Ends = [](const FIntRect& Rr, int32 Ax) -> TArray<FIntPoint>
		{
			if (Ax == 0) { const int32 Y = Rr.Min.Y; return { FIntPoint(Rr.Min.X - 1, Y), FIntPoint(Rr.Max.X, Y) }; }
			const int32 X = Rr.Min.X; return { FIntPoint(X, Rr.Min.Y - 1), FIntPoint(X, Rr.Max.Y) };
		};
		TArray<TPair<double, TPair<FIntPoint, FIntPoint>>> Pairs;
		for (const FIntPoint& Ea : Ends(Ra, Aa)) { for (const FIntPoint& Eb : Ends(Rb, Ab)) { Pairs.Add(TPair<double, TPair<FIntPoint, FIntPoint>>(FVector2D::Distance(FVector2D(Ea), FVector2D(Eb)), TPair<FIntPoint, FIntPoint>(Ea, Eb))); } }
		Pairs.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (const auto& Pr : Pairs)
			{
				const FIntPoint Ta = Pr.Value.Key, Tb = Pr.Value.Value;
				const int32 Da = Aa == 0 ? (Ta.X >= Ra.Max.X ? 1 : -1) : (Ta.Y >= Ra.Max.Y ? 1 : -1);
				const int32 Db = Ab == 0 ? (Tb.X >= Rb.Max.X ? 1 : -1) : (Tb.Y >= Rb.Max.Y ? 1 : -1);
				const bool bOk = Pass == 0 ? PathCmds(C, Ta, Aa, Da, Tb, Ab, Db, Out) : SearchCmds(C, Ta, Aa, Da, Tb, Ab, Db, Out);
				if (bOk && Out.Num() > 0) { return true; }
				Out.Reset();
			}
		}
		return false;
	}

	/** A depot beside straight track within Area, its doors to the track (the core joins it). */
	static bool DepotBeside(const UWbGame* G, const FIntRect& Area, FIntPoint Near, FIntPoint& Out, int32& OutExit)
	{
		const wbg::Core& C = G->Core();
		int32 Best = INT32_MAX;
		for (int32 Y = Area.Min.Y; Y < Area.Max.Y; ++Y)
		{
			for (int32 X = Area.Min.X; X < Area.Max.X; ++X)
			{
				const wbg::Tile T = C.tile(X, Y);
				if (T.station || T.depot) { continue; }
				TArray<TPair<FIntPoint, int32>> Cand;
				if (T.pieces == (1 << wbg::PieceWE)) { Cand.Add({ FIntPoint(X, Y - 1), 3 }); Cand.Add({ FIntPoint(X, Y + 1), 2 }); }
				else if (T.pieces == (1 << wbg::PieceSN)) { Cand.Add({ FIntPoint(X - 1, Y), 1 }); Cand.Add({ FIntPoint(X + 1, Y), 0 }); }
				for (const TPair<FIntPoint, int32>& Cd : Cand)
				{
					const int32 Score = FMath::Abs(Cd.Key.X - Near.X) + FMath::Abs(Cd.Key.Y - Near.Y);
					if (Score >= Best || !FreeTile(C, Cd.Key.X, Cd.Key.Y)) { continue; }
					const wbg::Result Rr = C.test(DepotCmd(Cd.Key, Cd.Value));
					if (!Rr.ok || Rr.pieces_added.empty()) { continue; }     // it must join the track
					Best = Score; Out = Cd.Key; OutExit = Cd.Value;
				}
			}
		}
		return Best != INT32_MAX;
	}

	/** Two stations joined by track (tile to tile through the pieces' edges; junctions taken as joined). */
	static bool Joined(const wbg::Core& C, uint32 A, uint32 B)
	{
		const wbg::StationView Va = C.station_view(A);
		if (!Va.id || Va.tiles.empty()) { return false; }
		// edges: bit 0 W, 1 E, 2 S, 3 N; the pieces WE SN SW SE NW NE
		static const uint8 Edges[6] = { 1 | 2, 4 | 8, 4 | 1, 4 | 2, 8 | 1, 8 | 2 };
		// a tile's edges where track ends: its pieces, or a platform's track along its axis
		auto EdgesAt = [&C](int32 X, int32 Y) -> uint8
		{
			const wbg::Tile T = C.tile(X, Y);
			uint8 E = 0;
			for (int32 Pc = 0; Pc < 6; ++Pc) { if (T.pieces & (1 << Pc)) { E |= Edges[Pc]; } }
			if (T.station) { E |= C.platform(X, Y).axis == 0 ? uint8(1 | 2) : uint8(4 | 8); }
			return E;
		};
		TSet<FIntPoint> Seen;
		TArray<FIntPoint> Q;
		for (const wbg::PlatformView& Pv : Va.tiles) { Q.Add(FIntPoint(Pv.x, Pv.y)); Seen.Add(FIntPoint(Pv.x, Pv.y)); }
		static const int32 Dx[4] = { -1, 1, 0, 0 }, Dy[4] = { 0, 0, -1, 1 };
		static const uint8 Back[4] = { 2, 1, 8, 4 };
		for (int32 I = 0; I < Q.Num() && I < 6000; ++I)
		{
			const FIntPoint T = Q[I];
			if (C.tile(T.X, T.Y).station == B) { return true; }
			const uint8 Out = EdgesAt(T.X, T.Y);
			for (int32 E = 0; E < 4; ++E)
			{
				if (!(Out & (1 << E))) { continue; }
				const FIntPoint N(T.X + Dx[E], T.Y + Dy[E]);
				if (Seen.Contains(N) || N.X < 0 || N.Y < 0 || N.X >= C.width() || N.Y >= C.height()) { continue; }
				if (!(EdgesAt(N.X, N.Y) & Back[E])) { continue; }
				Seen.Add(N); Q.Add(N);
			}
		}
		return false;
	}

	/** The vehicle kind of the wagon that carries a good (open, in this age), 0xFF none. */
	static uint8 WagonFor(const FWbChain& Ch, int32 Good)
	{
		for (const FWbVehicleInfo& V : Ch.Vehicles()) { if (!V.bEngine && V.Good == Good && !V.bLocked && V.bInAge) { return V.Kind; } }
		return 0xFF;
	}

	/** The works kind (index) that takes a good and may be placed now, -1 none. */
	static int32 WorksTaking(const FWbChain& Ch, int32 Good)
	{
		for (const FWbWorksKind& K : Ch.WorksKinds()) { if (!K.bLocked && K.Takes.Contains(Good)) { return K.Index; } }
		return -1;
	}
};

// ------------------------------------------------------------------------------------------------ trains in trouble

void FWbChain::FillTroubles()
{
	if (!FirstState.IsValid()) { FirstState = MakeShared<FWbFirstState>(); }
	FWbFirstState& St = *FirstState;
	TMap<uint32, FWbTrainTrouble> Out;
	if (!Game || bSandbox || bStandIn) { TroublesV.Reset(); return; }
	const wbg::Core& C = Game->Core();
	const double Now = FPlatformTime::Seconds();
	const float After = FWbTune::Get().F(TEXT("first.trouble_after_s"), 4.0f);
	const int32 People = GoodIndex(TEXT("passengers"));
	for (const wbg::TrainInfo& I : C.train_infos())
	{
		if (!I.has_engine) { continue; }
		FWbTrainTrouble T;
		T.Train = I.id;
		// its stations, in order, once each
		TArray<uint32> Stations;
		for (const wbg::Order& O : C.orders(I.id)) { if (O.kind == wbg::OrderKind::Station && O.target) { Stations.AddUnique(O.target); } }
		// what its wagons carry
		TArray<int32> Carries;
		for (wbg::VehicleKind K : I.vehicles) { uint8 Gd = 0; int32 Cap = 0; if (wbg::Core::vehicle_carries(K, Gd, Cap) && Cap > 0) { Carries.AddUnique(int32(Gd)); } }
		auto StationSite = [this](uint32 Id) { return Site(EWbSiteKind::Station, Id); };
		// a station of its orders other than From takes Good (passengers: one in another town)
		auto Taker = [&](int32 Good, uint32 From) -> bool
		{
			const FWbSite* Fs = From ? StationSite(From) : nullptr;
			for (uint32 S : Stations)
			{
				if (S == From) { continue; }
				const FWbSite* Ss = StationSite(S);
				if (!Ss || !Ss->TakesGoods.Contains(Good)) { continue; }
				if (Good == People && Fs && Fs->Town && Fs->Town == Ss->Town) { continue; }
				return true;
			}
			return false;
		};
		if (Stations.Num() < 2)
		{
			T.Kind = EWbTrouble::NoRoute; T.Picture = TEXT("pic_station");
		}
		else
		{
			// 1. goods aboard that no other station of its orders takes (the player's: 80 logs between two camps)
			const wbg::TrainLoad L = C.train_cargo(I.id);
			int32 AboardAll = 0;
			uint32 StuckFrom = 0;    // where the goods that go nowhere were taken on (not any wagon's: a train topped up
			                         // elsewhere carries logs from two stations, and only one lot goes nowhere)
			for (const wbg::VehicleLoad& V : L.vehicles)
			{
				if (!V.carries || V.amount <= 0) { continue; }
				AboardAll += V.amount;
				if (T.Kind != EWbTrouble::None) { if (T.Good == int32(V.good)) { T.Aboard += V.amount; } continue; }
				if (Taker(int32(V.good), V.from)) { continue; }
				// 3d (rule 28): on a demand map an asked good no place on its route asks for now: the cure is a town
				// elsewhere that asks for it (a served one first, else the invitation); none: it waits for the next ask
				if (bDemandV)
				{
					// s3d-b (the newcomer: the warning went stale within the minute): a town on its route whose ask was just
					// met asks again a game minute later: no trouble meanwhile
					bool bComing = false;
					for (uint32 S : Stations) { if (const FWbSite* Ss = StationSite(S)) { bComing |= Ss->Town && MetV.Contains(Ss->Town) && !AskOfTown(Ss->Town); } }
					if (bComing) { continue; }
					uint32 Cure = 0; bool bServedCure = false;
					for (const FWbAsk& A : AsksV)
					{
						if (int32(A.good) != int32(V.good)) { continue; }
						bool bOnRoute = false;
						for (uint32 Sa : A.stations) { bOnRoute |= Stations.Contains(Sa); }
						if (bOnRoute) { continue; }
						if (!Cure || (!A.invitation && !bServedCure)) { Cure = A.town; bServedCure = !A.invitation; }
					}
					if (Cure) { T.Kind = EWbTrouble::StuckGoods; T.Good = int32(V.good); T.Aboard = V.amount; StuckFrom = V.from; T.CureTown = Cure; continue; }
				}
				if (FWbFirstImpl::WorksTaking(*this, int32(V.good)) < 0) { continue; }    // no works could take it yet: nothing to cure
				T.Kind = EWbTrouble::StuckGoods; T.Good = int32(V.good); T.Aboard = V.amount; StuckFrom = V.from;
			}
			// 2. goods it loads on its route that no station of its orders takes at all (it will carry them for ever). A
			// route that takes them somewhere is left alone until goods really are aboard with nowhere to go (1.): two
			// camps and a sawmill by one of them deliver first, and say the rest when it happens
			if (T.Kind == EWbTrouble::None)
			{
				for (uint32 S : Stations)
				{
					const FWbSite* Ss = StationSite(S);
					if (!Ss) { continue; }
					for (int32 Gd : Ss->GivesGoods)
					{
						if (T.Kind != EWbTrouble::None || !Carries.Contains(Gd) || Taker(Gd, S) || Taker(Gd, 0)) { continue; }
						if (FWbFirstImpl::WorksTaking(*this, Gd) < 0) { continue; }
						T.Kind = EWbTrouble::StuckGoods; T.Good = Gd;
					}
				}
			}
			// 3. nothing on its route that its wagons carry (wrong wagons, or none), and nothing aboard
			if (T.Kind == EWbTrouble::None && AboardAll == 0)
			{
				bool bFits = false;
				int32 Given = -1;
				for (uint32 S : Stations)
				{
					const FWbSite* Ss = StationSite(S);
					if (!Ss) { continue; }
					for (int32 Gd : Ss->GivesGoods)
					{
						bFits |= Carries.Contains(Gd);
						// the good to bring wagons for: a raw good first (logs), passengers last
						if (Given < 0 || (Given == People && Gd != People)) { if (FWbFirstImpl::WagonFor(*this, Gd) != 0xFF) { Given = Gd; } }
					}
				}
				if (!bFits && Given >= 0) { T.Kind = EWbTrouble::NothingToCarry; T.Good = Given; T.CureWagon = FWbFirstImpl::WagonFor(*this, Given); }
			}
			if (T.Kind == EWbTrouble::StuckGoods)
			{
				T.CureWorksKind = FWbFirstImpl::WorksTaking(*this, T.Good);
				// beside a station of its orders other than where the goods came from, one that does not give them itself
				// first (else what it loads there goes nowhere in turn), the nearest to the train
				uint32 From = StuckFrom;
				if (!From)
				{
					// nothing aboard yet: it loads next where it heads now, so the works goes by another of its stations
					const std::vector<wbg::Order> Od = C.orders(I.id);
					if (Od.size() > 0)
					{
						const wbg::Order& Cur = Od[size_t(FMath::Clamp(I.current_order, 0, int32(Od.size()) - 1))];
						if (Cur.kind == wbg::OrderKind::Station) { From = Cur.target; }
					}
				}
				FVector Ep = FVector::ZeroVector;
				const bool bEp = Game->GetTrains() && Game->GetTrains()->EnginePos(I.id, Ep);
				double Best = 1e30;
				for (uint32 S : Stations)
				{
					const FWbSite* Ss = StationSite(S);
					if (!Ss || S == From || Ss->TakesGoods.Contains(T.Good)) { continue; }     // one that takes it already cures nothing
					double Score = (bEp ? FVector::Dist2D(Ss->Anchor, Ep) : 0.0) + (Ss->GivesGoods.Contains(T.Good) ? 1e7 : 0.0) + double(S);
					if (Score < Best) { Best = Score; T.CureStation = S; }
				}
			}
		}
		if (const FWbGood* Gg = Good(T.Good)) { if (T.Kind != EWbTrouble::NoRoute) { T.Picture = Gg->Picture; } }
		if (T.Kind == EWbTrouble::None) { St.KindWas.Remove(I.id); St.Since.Remove(I.id); continue; }
		// held a while before it is told: a train whose orders are being set up is not nagged at; a train still in its
		// depot is the guide's (it is not out yet)
		uint8& Was = St.KindWas.FindOrAdd(I.id, 0xFF);
		double& Since = St.Since.FindOrAdd(I.id, Now);
		if (Was != uint8(T.Kind)) { Was = uint8(T.Kind); Since = Now; }
		T.Since = Since;
		T.bShown = I.depot == 0 && Now - Since >= After;
		// step 3b: a train told of its trouble and sent to its depot keeps it there (its cure is the depot's: cure_wagons)
		if (I.depot != 0) { if (const FWbTrainTrouble* Prev = TroublesV.Find(I.id)) { T.bShown |= Prev->bShown && Prev->Kind == T.Kind; } }
		Out.Add(I.id, T);
	}
	// what was cured: a "start it" step follows for a train cured in its depot
	for (const TPair<uint32, FWbTrainTrouble>& Kv : TroublesV) { if (Kv.Value.bShown && !Out.Contains(Kv.Key)) { St.CuredTrain = Kv.Key; } }
	TroublesV = MoveTemp(Out);
	// the tray: one icon a train while its trouble lasts (FWbChain::Tick keeps it alive), a new one when it changes
	for (const TPair<uint32, FWbTrainTrouble>& Kv : TroublesV)
	{
		const FWbTrainTrouble& T = Kv.Value;
		if (!T.bShown || !bFilled) { continue; }
		const uint32* Told = St.NewsOf.Find(T.Train);
		bool bStill = false;
		if (Told) { for (const FWbNews& N : NewsV) { if (N.Id == *Told && N.Kind == EWbNewsKind::TrainStuck && N.Good == T.Good && N.Station == uint32(T.Kind)) { bStill = true; } } }
		if (bStill) { continue; }
		if (Told) { const uint32 Old = *Told; NewsV.RemoveAll([Old](const FWbNews& N) { return N.Id == Old; }); }
		const TCHAR* What = T.Kind == EWbTrouble::StuckGoods ? TEXT("nowhere to unload") : T.Kind == EWbTrouble::NothingToCarry ? TEXT("nothing to load") : TEXT("no route");
		FIntPoint Tile(-1, -1);
		FVector Ep;
		if (Game->GetTrains() && Game->GetTrains()->EnginePos(T.Train, Ep)) { const FVector M = Wb::ToMap(Ep); Tile = FIntPoint(FMath::FloorToInt(M.X), FMath::FloorToInt(M.Y)); }
		PostNews(EWbNewsKind::TrainStuck, T.Picture.IsNone() ? FName(TEXT("veh_tank_engine")) : T.Picture, FString::Printf(TEXT("Train %u: %s"), T.Train, What), Tile, T.Train, uint32(T.Kind));
		NewsV[0].Good = T.Good;
		St.NewsOf.Add(T.Train, NewsV[0].Id);
	}
	for (auto It = St.NewsOf.CreateIterator(); It; ++It) { const FWbTrainTrouble* T = TroublesV.Find(It.Key()); if (!T || !T->bShown) { It.RemoveCurrent(); } }
}

// ------------------------------------------------------------------------------------------------ the first chain

void FWbChain::FillFirst(FWbGuide& Gd)
{
	if (!FirstState.IsValid()) { FirstState = MakeShared<FWbFirstState>(); }
	FWbFirstState& St = *FirstState;
	if (!Game || bSandbox || bStandIn) { return; }
	const wbg::Core& C = Game->Core();
	const int32 Logs0 = GoodIndex(TEXT("logs")), Timber0 = GoodIndex(TEXT("timber"));
	if (Logs0 < 0 || Timber0 < 0) { return; }
	// done for good once timber has been made (a sawmill's count is kept in the save) or is in the stock
	if (!bFirstDone)
	{
		if (StockOf(Timber0) > 0) { bFirstDone = true; }
		for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Works && S.Made > 0) { bFirstDone = true; } }
	}
	// step 3: the second age's first chain, led the same way: a clay pit, its station, a clay train, a station, the
	// brickworks, bricks (the plan, section 9), until the first bricks; the first age's chain until the first timber
	const int32 Clay = GoodIndex(TEXT("clay")), Bricks = GoodIndex(TEXT("bricks"));
	const bool bBrick = bFirstDone && AgeV >= 1 && Clay >= 0 && Bricks >= 0;
	if (bBrick && !bBrickDone)
	{
		if (StockOf(Bricks) > 0) { bBrickDone = true; }
		for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Works && S.KindId == TEXT("brickworks") && S.Made > 0) { bBrickDone = true; } }
	}
	// step 3: then the age's new idea led the same way, iron riding on: the ironworks (the chain's source), its
	// station, a flat-wagon train, a station, the steelworks, steel; once Steel is open, until the first steel
	const int32 Iron = GoodIndex(TEXT("iron")), SteelG = GoodIndex(TEXT("steel"));
	bool bSteelOpen = false;
	for (const FWbWorksKind& K : WorksKindsV) { bSteelOpen |= K.Id == TEXT("steelworks") && !K.bLocked; }
	const bool bSteel = bBrick && bBrickDone && bSteelOpen && Iron >= 0 && SteelG >= 0;
	if (bSteel && !bSteelDone)
	{
		if (StockOf(SteelG) > 0) { bSteelDone = true; }
		for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Works && S.KindId == TEXT("steelworks") && S.Made > 0) { bSteelDone = true; } }
	}
	const int32 Logs = bSteel ? Iron : bBrick ? Clay : Logs0, Timber = bSteel ? SteelG : bBrick ? Bricks : Timber0;     // the raw good and the made one of this chain
	const int32 SrcKind = bBrick ? 3 : 0;     // FWbSite::Source of its source (0 a camp, 3 a clay pit; the steel chain's source is the ironworks)
	const bool bChainDone = bSteel ? bSteelDone : bBrick ? bBrickDone : bFirstDone;
	const bool bLater = bBrick;     // a chain of the second age: the works first, the first age's trains and depots left alone
	auto IsSrc = [bSteel, SrcKind](const FWbSite& X) { return bSteel ? X.Kind == EWbSiteKind::Works && X.KindId == TEXT("ironworks") : X.Kind == EWbSiteKind::Source && X.Source == SrcKind; };
	int32 SawKind = -1;
	for (const FWbWorksKind& K : WorksKindsV) { if (K.Makes.Contains(Timber)) { SawKind = K.Index; } }
	const int32 SawKindForPlan = SawKind;
	const FVector Focus = Game->GetRig() ? Game->GetRig()->Target().Focus : FVector::ZeroVector;
	auto SiteRing = [&](const FWbSite& S, const TCHAR* Kind)
	{
		FWbGuideRing R;
		R.Kind = Kind; R.Picture = S.Picture; R.Id = S.Id; R.Tiles = S.Tiles;
		if (R.Tiles.Width() <= 0 || R.Tiles.Height() <= 0 || R.Tiles.Width() > 5 || R.Tiles.Height() > 5)
		{
			const FIntPoint Mc = R.Tiles.Width() > 0 && R.Tiles.Height() > 0 ? FIntPoint((R.Tiles.Min.X + R.Tiles.Max.X) / 2, (R.Tiles.Min.Y + R.Tiles.Max.Y) / 2)
				: FIntPoint(FMath::FloorToInt(S.Anchor.X / Wb::TileUU), FMath::FloorToInt(-S.Anchor.Y / Wb::TileUU));
			R.Tiles = FIntRect(Mc.X - 2, Mc.Y - 2, Mc.X + 3, Mc.Y + 3);
		}
		R.World = S.Anchor; R.World.Z -= S.Kind == EWbSiteKind::Works ? 2000.0 : 900.0;
		R.RadiusUU = float(FMath::Max(S.Tiles.Width(), S.Tiles.Height()) * Wb::TileUU * 0.75);
		Gd.Rings.Add(R);
		if (!Gd.bGoTo) { Gd.GoTo = S.Anchor; Gd.bGoTo = true; }
	};
	auto TrainRing = [&](uint32 Train)
	{
		FVector Ep;
		if (!Game->GetTrains() || !Game->GetTrains()->EnginePos(Train, Ep)) { return; }
		const FVector M = Wb::ToMap(Ep);
		const FIntPoint Tl(FMath::FloorToInt(M.X), FMath::FloorToInt(M.Y));
		FWbGuideRing R;
		R.Kind = TEXT("train"); R.Picture = TEXT("veh_tank_engine"); R.Id = Train; R.Tiles = FIntRect(Tl.X - 1, Tl.Y - 1, Tl.X + 2, Tl.Y + 2);
		R.World = FWbFirstImpl::TileWorld(Game, Tl.X + 0.5, Tl.Y + 0.5); R.RadiusUU = 900.0f;
		Gd.Rings.Add(R);
		if (!Gd.bGoTo) { Gd.GoTo = Ep; Gd.bGoTo = true; }
	};
	auto DepotRing = [&](const wbg::DepotView& Dv)
	{
		FWbGuideRing R;
		R.Kind = TEXT("depot"); R.Picture = TEXT("depot"); R.Id = Dv.id; R.Tiles = FIntRect(Dv.x, Dv.y, Dv.x + 1, Dv.y + 1);
		R.World = FWbFirstImpl::TileWorld(Game, Dv.x + 0.5, Dv.y + 0.5); R.RadiusUU = 1100.0f;
		Gd.Rings.Add(R);
		if (!Gd.bGoTo) { Gd.GoTo = R.World; Gd.bGoTo = true; }
	};
	auto Nearest = [&](TFunctionRef<bool(const FWbSite&)> Want) -> const FWbSite*
	{
		const FWbSite* Best = nullptr; double Bd = 1e30;
		for (const FWbSite& S : SitesV) { if (Want(S)) { const double D = FVector::DistSquared2D(S.Anchor, Focus); if (D < Bd) { Bd = D; Best = &S; } } }
		return Best;
	};
	// a ghost of a works where it fits: beside Station, or (Station 0) a short line off from Near
	auto Ghost = [&](int32 KindIndex, uint32 Station, const FIntRect& Near)
	{
		if (!WorksKindsV.IsValidIndex(KindIndex)) { return; }
		const FWbWorksKind& K = WorksKindsV[KindIndex];
		// s3c-c (smoke_first's second sawmill refused on a slope, the track helper's finding): with the leads off the Works
		// tool no longer snaps to this ghost, so a click builds the tool's own footprint, turned as the tool is: the spot
		// is looked for in that turn only, so the place the guide knows is one the game accepts for that click
		const int32 OnlyTurn = FWbTune::Get().F(TEXT("guide.leads"), 0.0f) < 0.5f ? (Game->Tools().WorksTurn & 1) : -1;
		const uint64 Key = (uint64(Station) << 32) ^ (uint64(uint32(KindIndex)) << 24) ^ uint64(uint32(Near.Min.X * 1024 + Near.Min.Y)) ^ (uint64(OnlyTurn + 1) << 60);
		const uint64 Rev = C.revision();
		const double Now = FPlatformTime::Seconds();
		if (Key != St.GhostKey || (Rev != St.GhostRev && Now - St.GhostAt > 0.5))
		{
			St.GhostKey = Key; St.GhostRev = Rev; St.GhostAt = Now;
			St.bGhostOk = FWbFirstImpl::FindWorksSite(Game, *this, Station, Near, K, St.Gx, St.Gy, St.Gt, St.GTiles, OnlyTurn);
		}
		if (!St.bGhostOk) { return; }
		Gd.bGhost = true; Gd.GhostKind = K.CoreKind; Gd.GhostX = St.Gx; Gd.GhostY = St.Gy; Gd.GhostTurn = St.Gt; Gd.GhostTiles = St.GTiles; Gd.GhostStation = Station;
		Gd.GoTo = FWbFirstImpl::TileWorld(Game, (St.GTiles.Min.X + St.GTiles.Max.X) * 0.5, (St.GTiles.Min.Y + St.GTiles.Max.Y) * 0.5); Gd.bGoTo = true;
	};

	// round 2: a ghost of a rail command (station, line, depot), shown by the tools' preview with no tool in hand
	auto CmdGhost = [&](const TCHAR* What, const wbg::Cmd& Cm, const FIntRect& Tiles)
	{
		if (!C.test(Cm).ok) { return false; }
		Gd.CmdGhost = What; Gd.CmdKind = int32(Cm.kind); Gd.CmdX = Cm.x; Gd.CmdY = Cm.y; Gd.CmdX1 = Cm.x1; Gd.CmdY1 = Cm.y1; Gd.CmdDir = Cm.dir; Gd.CmdPiece = Cm.piece;
		Gd.CmdTiles = Tiles;
		Gd.GoTo = FWbFirstImpl::TileWorld(Game, (Tiles.Min.X + Tiles.Max.X) * 0.5, (Tiles.Min.Y + Tiles.Max.Y) * 0.5); Gd.bGoTo = true;
		return true;
	};
	// the first line as a plan from a camp (or from the station by it), kept while its key stays (each part is asked
	// of the core again when it is shown)
	auto GetPlan = [&](const FWbSite& CampS, uint32 FixedStation) -> const FWbFirstState::FPlan*
	{
		if (SawKindForPlan < 0) { return nullptr; }
		const uint64 Key = (uint64(CampS.Id) << 32) | FixedStation;
		// step 3: plans kept per source (the camera's nearest pit may change from frame to frame: each plan asks the core
		// hundreds of tests), forgotten when the map changes
		if (St.PlansRev != C.revision()) { St.PlansRev = C.revision(); St.Plans.Reset(); }
		if (Key != St.PlanKey)
		{
			if (const FWbFirstState::FPlan* Cached = St.Plans.Find(Key)) { St.PlanKey = Key; St.Plan = *Cached; return St.Plan.bOk ? &St.Plan : nullptr; }
		}
		if (Key != St.PlanKey)
		{
			St.PlanKey = Key;
			FIntRect Fa; int32 Axis = 0;
			const bool bFixed = FixedStation && FWbFirstImpl::StationRect(C, FixedStation, Fa);
			if (bFixed) { const wbg::StationView V = C.station_view(FixedStation); Axis = V.tiles.empty() ? 0 : V.tiles[0].axis; }
			FWbFirstImpl::PlanLine(Game, *this, CampS.Tiles, bFixed ? &Fa : nullptr, Axis, WorksKindsV[SawKindForPlan], St.Plan);
			UE_LOG(LogWb, Display, TEXT("LogWb: first: plan from camp %u (station %u): %s"), CampS.Id, FixedStation, St.Plan.bOk ? TEXT("found") : TEXT("none"));
			St.Plans.Add(Key, St.Plan);
		}
		return St.Plan.bOk ? &St.Plan : nullptr;
	};

	// ---- what stands ----
	const std::vector<wbg::TrainInfo> Infos = C.train_infos();
	const std::vector<wbg::DepotView> Ds = C.depots();
	bool bCampServed = false, bSaw = false, bSawServed = false;
	for (const FWbSite& S : SitesV)
	{
		if (IsSrc(S)) { bCampServed |= S.bServed; }
		if (S.Kind == EWbSiteKind::Works && S.WorksKind == SawKind) { bSaw = true; bSawServed |= S.bServed; }
	}
	// step 3 round 3: the steel chain's iron leaves from a station of its own by the ironworks, one no other train calls
	// at: its line never touches the ironworks' busy line (where the coal and ore trains run), so it needs no junction
	// and no signals
	auto OwnIronSt = [&](const FWbSite& X)
	{
		if (X.Kind != EWbSiteKind::Station || !X.GivesGoods.Contains(Logs)) { return false; }
		for (uint32 T : C.trains_calling_at(X.Id))
		{
			const wbg::TrainInfo Ti = C.train(T);
			bool bIron = false;
			for (wbg::VehicleKind K : Ti.vehicles) { uint8 G = 0; int32 Cap = 0; bIron |= C.vehicle_carries_now(K, G, Cap) && int32(G) == Logs; }
			if (!bIron) { return false; }
		}
		return true;
	};
	if (bSteel) { bCampServed = false; for (const FWbSite& S : SitesV) { bCampServed |= OwnIronSt(S); } }
	// the log train: an engine with a log wagon (the one with the best route first)
	auto CarriesLogs = [&](const wbg::TrainInfo& I) { for (wbg::VehicleKind K : I.vehicles) { uint8 G = 0; int32 Cap = 0; if (C.vehicle_carries_now(K, G, Cap) && int32(G) == Logs) { return true; } } return false; };
	const wbg::TrainInfo* LogTrain = nullptr;
	const wbg::TrainInfo* AnyEngine = nullptr;
	// step 3: in the brick chain the trains of the first age are busy elsewhere: only an engine standing in a depot with
	// no wagons (or only this chain's) is the one to give wagons to
	auto FreeEngine = [&](const wbg::TrainInfo& I)
	{
		if (!bLater) { return true; }
		if (!I.depot) { return false; }
		for (wbg::VehicleKind K : I.vehicles) { uint8 G = 0; int32 Cap = 0; if (!wbg::is_engine(K) && !wbg::is_tender(K) && !(C.vehicle_carries_now(K, G, Cap) && int32(G) == Logs)) { return false; } }
		return true;
	};
	for (const wbg::TrainInfo& I : Infos)
	{
		if (!I.has_engine) { continue; }
		if (!AnyEngine && FreeEngine(I)) { AnyEngine = &I; }
		if (!CarriesLogs(I)) { continue; }
		if (!LogTrain || (TroublesV.Contains(LogTrain->id) && !TroublesV.Contains(I.id))) { LogTrain = &I; }
	}
	const FWbTrainTrouble* LogTrouble = LogTrain ? TroublesV.Find(LogTrain->id) : nullptr;
	const bool bLogLine = LogTrain && !LogTrouble && C.orders(LogTrain->id).size() >= 2;

	// ---- the links, for the goal card ----
	if (!bChainDone)
	{
		auto Link = [&Gd](const TCHAR* Id, const TCHAR* Pic, bool bDone, bool bTrouble = false) { FWbChainLink L; L.Id = Id; L.Picture = Pic; L.bDone = bDone; L.bTrouble = bTrouble; Gd.Links.Add(L); };
		Link(TEXT("camp"), bSteel ? TEXT("works_ironworks") : bBrick ? TEXT("works_clay_pit") : TEXT("site_camp"), true);
		Link(TEXT("camp_station"), TEXT("pic_station"), bCampServed);
		Link(TEXT("train"), bSteel ? TEXT("pic_veh_log_wagon_iron") : bBrick ? TEXT("pic_veh_open_wagon_clay") : TEXT("pic_veh_log_wagon_loaded"), bLogLine && !LogTrain->lost && LogTrain->status != wbg::TrainStatus::NoWay, LogTrain && (LogTrouble || LogTrain->lost || LogTrain->status == wbg::TrainStatus::NoWay));
		Link(TEXT("works_station"), TEXT("pic_station"), bSawServed);
		Link(TEXT("works"), bSteel ? TEXT("works_steelworks") : bBrick ? TEXT("works_brickworks") : TEXT("works_sawmill"), bSaw);
		if (bSteel)
		{
			// the second arm: coal into the same station (the coal well of the steelworks' chip, red until it comes)
			bool bCoalIn = false;
			for (const FWbSite& S : SitesV) { if (S.Kind == EWbSiteKind::Works && S.KindId == TEXT("steelworks")) { for (const FWbGoodCount& G : S.Inputs) { const FWbGood* Gg = Good(G.Good); bCoalIn |= Gg && Gg->Id == TEXT("coal") && G.Count > 0; } } }
			Link(TEXT("coal"), TEXT("good_coal"), bCoalIn, bSaw && !bCoalIn && bLogLine);
		}
		Link(TEXT("timber"), bSteel ? TEXT("good_steel") : bBrick ? TEXT("good_bricks") : TEXT("good_timber"), false);
		Gd.bFirst = true;
	}
	else if (AgeV >= 2) { FillAge3Row(Gd); }     // step 4a: the third age's goal row (WbChainScript3.cpp's neighbour, section 11)
	auto Present = [&Gd](const TCHAR* Id) { for (int32 i = 0; i < Gd.Links.Num(); ++i) { if (Gd.Links[i].Id == FName(Id)) { Gd.Present = i; } } };

	// ---- a train in trouble: its cure is the step (in the first chain and after it) ----
	const FWbTrainTrouble* Tr = nullptr;
	// step 4a : a new age's first lead wins over an old train's trouble through the turn and the
	// minute after it, until the player acts (a player's own game has a troubled train somewhere at its gate)
	const double NowT = FPlatformTime::Seconds();
	const bool bTurnLead = TurnV.Serial > 0 && (TurnV.bOn || (NowT - TurnEndedAt < double(FWbTune::Get().F(TEXT("turn.lead_s"), 60.0f)) && Game->ExecSerial == TurnEndExec));
	for (const TPair<uint32, FWbTrainTrouble>& Kv : TroublesV) { if (!bTurnLead && Kv.Value.bShown && (!Tr || Kv.Key < Tr->Train)) { Tr = &Kv.Value; } }
	if (!Tr && LogTrouble && !bChainDone) { Tr = LogTrouble; }     // in the first chain, the log train's trouble at once (even in its depot)
	const bool bPanelOf = [&]() { return Tr && Game->Panel == EWbPanel::Train && Game->PanelId == Tr->Train; }();
	if (Tr)
	{
		const wbg::TrainInfo I = C.train(Tr->Train);
		Gd.Train = Tr->Train;
		switch (Tr->Kind)
		{
		case EWbTrouble::StuckGoods:
			Gd.Step = TEXT("cure_works"); Gd.Button = TEXT("tool_works");
			if (WorksKindsV.IsValidIndex(Tr->CureWorksKind)) { Gd.Tile = FName(*FString::Printf(TEXT("works_kind_%d"), Tr->CureWorksKind)); Ghost(Tr->CureWorksKind, Tr->CureStation, FIntRect()); }
			if (Tr->CureTown) { if (const FWbTown* Tw = Town(Tr->CureTown)) { Gd.GoTo = Tw->Anchor; Gd.bGoTo = true; } }     // 3d: the town that asks for it
			if (const FWbGood* Gg = Good(Tr->Good)) { Gd.Good = Gg->Picture; }
			Present(TEXT("works"));
			break;
		case EWbTrouble::NothingToCarry:
			if (I.depot)
			{
				// in its depot: the buy tray with the right wagon
				Gd.Step = TEXT("cure_wagons"); Gd.Button = NAME_None;
				Gd.Glow.Add(TEXT("depot_new"));
				if (Tr->CureWagon != 0xFF) { Gd.Glow.Add(FName(*FString::Printf(TEXT("buy_%d"), int32(Tr->CureWagon)))); }
				for (const wbg::DepotView& Dv : Ds) { if (Dv.id == I.depot) { DepotRing(Dv); } }
			}
			else { Gd.Step = TEXT("cure_to_depot"); Gd.Button = TEXT("trains"); Gd.Glow.Add(TEXT("train_depot")); TrainRing(Tr->Train); }
			if (const FWbGood* Gg = Good(Tr->Good)) { Gd.Good = Gg->Picture; }
			Present(TEXT("train"));
			break;
		default:
			Gd.Step = TEXT("cure_orders"); Gd.Button = bPanelOf || I.depot ? FName(NAME_None) : FName(TEXT("trains")); Gd.Glow.Add(TEXT("order_add")); Gd.Glow.Add(TEXT("depot_open"));
			// step 3 round 2 (the brick proof): with its card open, the two stations of the chain ringed, as when its orders
			// are first set (picking had nothing to aim at)
			if (bPanelOf)
			{
				if (const FWbSite* S = Nearest([Logs](const FWbSite& X) { return X.Kind == EWbSiteKind::Station && X.GivesGoods.Contains(Logs); })) { SiteRing(*S, TEXT("station")); }
				if (const FWbSite* S = Nearest([Logs](const FWbSite& X) { return X.Kind == EWbSiteKind::Station && X.TakesGoods.Contains(Logs); })) { SiteRing(*S, TEXT("station")); }
			}
			if (I.depot) { for (const wbg::DepotView& Dv : Ds) { if (Dv.id == I.depot && Game->Panel != EWbPanel::Depot && !bPanelOf) { DepotRing(Dv); } } }
			else if (!bPanelOf) { TrainRing(Tr->Train); }
			Present(TEXT("train"));
			break;
		}
		return;
	}
	// a train cured in its depot, still standing there: start it
	if (St.CuredTrain)
	{
		const wbg::TrainInfo I = C.train(St.CuredTrain);
		if (I.id && I.has_engine && I.depot && I.stopped)
		{
			Gd.Step = TEXT("start_train"); Gd.Train = I.id; Gd.Glow.Add(TEXT("depot_go")); Gd.Glow.Add(TEXT("train_go"));
			for (const wbg::DepotView& Dv : Ds) { if (Dv.id == I.depot) { DepotRing(Dv); } }
			Present(TEXT("train"));
			return;
		}
		if (!I.id || !I.depot) { St.CuredTrain = 0; }
	}
	if (bChainDone) { return; }

	// ---- the first chain, whatever was built first ----
	const FWbSite* Camp = Nearest([&IsSrc](const FWbSite& X) { return IsSrc(X) && !X.bDormant; });
	// step 3: the brick chain begins with the brickworks (the turn's ghost): beside the far end of a line from the
	// nearest clay pit (the plan's), one click builds it; then the pit's station, the line, the train as in the first
	if (bLater && !bSaw && SawKind >= 0)
	{
		Gd.Step = bSteel ? TEXT("place_steelworks") : TEXT("place_brickworks"); Gd.Button = TEXT("tool_works");
		Gd.Tile = FName(*FString::Printf(TEXT("works_kind_%d"), SawKind));
		// the steelworks (the plan, section 9): beside the far station of a coal line that stands (coal comes there
		// already; only iron needs a train, from the ironworks' station); else at the end of a new line from there
		bool bBeside = false;
		if (bSteel)
		{
			const int32 CoalG = GoodIndex(TEXT("coal")), OreG = GoodIndex(TEXT("iron_ore"));
			for (const wbg::TrainInfo& I : Infos)
			{
				if (bBeside || !I.has_engine) { continue; }
				bool bCoal = false;
				for (wbg::VehicleKind K : I.vehicles) { uint8 G = 0; int32 Cap = 0; bCoal |= C.vehicle_carries_now(K, G, Cap) && int32(G) == CoalG; }
				if (!bCoal) { continue; }
				for (const wbg::Order& O : C.orders(I.id))
				{
					const FWbSite* Ss = O.kind == wbg::OrderKind::Station ? Site(EWbSiteKind::Station, O.target) : nullptr;
					if (!Ss || Ss->GivesGoods.Contains(CoalG) || Ss->TakesGoods.Contains(OreG)) { continue; }     // not the pit's, not the ironworks'
					if (GhostWorks(SawKind, O.target, FIntRect(), Gd)) { bBeside = true; SiteRing(*Ss, TEXT("station")); break; }
				}
			}
		}
		if (bBeside) {}
		else if (const FWbSite* Pit = Nearest([&IsSrc](const FWbSite& X) { return IsSrc(X) && !X.bDormant; }))
		{
			const FWbSite* PitSt = nullptr;
			for (int32 Li : Pit->Linked) { if (SitesV.IsValidIndex(Li) && SitesV[Li].Kind == EWbSiteKind::Station) { PitSt = &SitesV[Li]; break; } }
			const FWbFirstState::FPlan* Pp = GetPlan(*Pit, PitSt ? PitSt->Id : 0);
			wbg::Cmd Pw; Pw.kind = wbg::CmdKind::PlaceWorks;
			if (Pp) { Pw.x = Pp->WorksX; Pw.y = Pp->WorksY; Pw.dir = uint8(Pp->WorksTurn); Pw.target = WorksKindsV[SawKind].CoreKind; }
			const wbg::Result Pr = Pp ? C.test(Pw) : wbg::Result();
			if (Pp && (Pr.ok || !Pr.missing.empty()))     // (the steelworks: shown before its bricks are saved)
			{
				Gd.bGhost = true; Gd.GhostKind = int32(Pw.target); Gd.GhostX = Pw.x; Gd.GhostY = Pw.y; Gd.GhostTurn = Pw.dir; Gd.GhostTiles = Pp->Works; Gd.GhostStation = 0;
				Gd.GoTo = FWbFirstImpl::TileWorld(Game, (Pp->Works.Min.X + Pp->Works.Max.X) * 0.5, (Pp->Works.Min.Y + Pp->Works.Max.Y) * 0.5); Gd.bGoTo = true;
			}
			else { Ghost(SawKind, 0, Pit->Tiles); }
			SiteRing(*Pit, bSteel ? TEXT("works") : TEXT("source"));
		}
		Present(TEXT("works"));
		return;
	}
	// 3b (rule 25): on a map with works on it the first line runs from the core's start camp to its start sawmill
	const bool bWorksMap = C.works_map();
	const FWbSite* StartCampS = nullptr;
	const FWbSite* StartWorksS = nullptr;
	if (bWorksMap && !bLater)
	{
		const uint32 Sc = C.start_camp(), Sw = C.start_works();
		for (const FWbSite& X : SitesV) { if (X.Kind != EWbSiteKind::Station && X.Id == Sc && Sc) { StartCampS = &X; } if (X.Kind == EWbSiteKind::Works && X.Id == Sw && Sw) { StartWorksS = &X; } }
	}
	if (!bCampServed && !bSteel && bWorksMap && StartCampS && !StartCampS->bServed)
	{
		Gd.Step = TEXT("serve_camp"); Gd.Button = TEXT("tool_station");
		SiteRing(*StartCampS, TEXT("source"));
		const FVector2D To = StartWorksS ? FVector2D((StartWorksS->Tiles.Min.X + StartWorksS->Tiles.Max.X) * 0.5, (StartWorksS->Tiles.Min.Y + StartWorksS->Tiles.Max.Y) * 0.5) : FVector2D::ZeroVector;
		FIntRect Sr; int32 Ax = 0;
		if (FWbFirstImpl::StationByCamp(Game, StartCampS->Tiles, Sr, Ax, StartWorksS ? &To : nullptr)) { CmdGhost(TEXT("station"), FWbFirstImpl::StationCmd(Sr, Ax), Sr); }
		Present(TEXT("camp_station"));
		return;
	}
	if (!bCampServed && !bSteel)
	{
		Gd.Step = TEXT("serve_camp"); Gd.Button = TEXT("tool_station");
		if (const FWbSite* S = Nearest([&IsSrc](const FWbSite& X) { return IsSrc(X) && !X.bServed && !X.bDormant; }))
		{
			SiteRing(*S, TEXT("source"));
			// s3b-game-c1: a later chain's line on a works map has both its ends pinned: the source and the map's works of
			// the chain (after the turn, the brickworks the glide ended on)
			if (bLater && bWorksMap && SawKind >= 0)
			{
				const FWbSite* W = nullptr; double Wd = 1e30;
				for (const FWbSite& X : SitesV) { if (X.Kind == EWbSiteKind::Works && X.WorksKind == SawKind) { const double D = FVector::DistSquared2D(X.Anchor, S->Anchor); if (D < Wd) { Wd = D; W = &X; } } }
				if (W) { SiteRing(*W, TEXT("works")); }
			}
			// round 2: a ghost of the station, where the first line has room (else simply by the camp)
			bool bShown = false;
			if (const FWbFirstState::FPlan* Pl = GetPlan(*S, 0)) { bShown = CmdGhost(TEXT("station"), FWbFirstImpl::StationCmd(Pl->A, Pl->Axis), Pl->A); }
			FIntRect Sr; int32 Ax = 0;
			if (!bShown && FWbFirstImpl::StationByCamp(Game, S->Tiles, Sr, Ax)) { CmdGhost(TEXT("station"), FWbFirstImpl::StationCmd(Sr, Ax), Sr); }
		}
		Present(TEXT("camp_station"));
		return;
	}
	// the log train's route: a sawmill beside a station of it when it has one; else a short line off from the camp
	uint32 RouteStation = 0;
	if (LogTrain)
	{
		for (const wbg::Order& O : C.orders(LogTrain->id))
		{
			if (O.kind != wbg::OrderKind::Station) { continue; }
			const FWbSite* Ss = Site(EWbSiteKind::Station, O.target);
			if (Ss && !Ss->GivesGoods.Contains(Logs)) { RouteStation = O.target; break; }
		}
	}
	if (!RouteStation)
	{
		// no train yet: a station already built that reaches nothing (the line's far end) is where the sawmill belongs
		if (const FWbSite* S = Nearest([](const FWbSite& X) { return X.Kind == EWbSiteKind::Station && X.GivesGoods.Num() == 0 && X.TakesGoods.Num() == 0 && X.Town == 0; })) { RouteStation = S->Id; }
	}
	// the station by the camp (the line's start) and the plan from it
	const FWbSite* Served = Nearest([&IsSrc](const FWbSite& X) { return IsSrc(X) && X.bServed; });
	const FWbSite* CampSt = bSteel ? Nearest(OwnIronSt) : Nearest([Logs](const FWbSite& X) { return X.Kind == EWbSiteKind::Station && X.GivesGoods.Contains(Logs); });
	const FWbFirstState::FPlan* Pl = Served && CampSt ? GetPlan(*Served, CampSt->Id) : nullptr;
	FIntRect CampStRect; int32 CampStAxis = 0;
	const bool bCampStRect = CampSt && FWbFirstImpl::StationRect(C, CampSt->Id, CampStRect);
	if (bCampStRect) { const wbg::StationView V = C.station_view(CampSt->Id); CampStAxis = V.tiles.empty() ? 0 : V.tiles[0].axis; }
	if (!bSaw)
	{
		Gd.Step = TEXT("place_sawmill"); Gd.Button = TEXT("tool_works");
		if (SawKind >= 0) { Gd.Tile = FName(*FString::Printf(TEXT("works_kind_%d"), SawKind)); }
		FIntRect Near;
		if (Served && Served->Linked.Num() && SitesV.IsValidIndex(Served->Linked[0])) { Near = SitesV[Served->Linked[0]].Tiles; }
		else if (Served) { Near = Served->Tiles; }
		wbg::Cmd Pw; Pw.kind = wbg::CmdKind::PlaceWorks;
		if (Pl) { Pw.x = Pl->WorksX; Pw.y = Pl->WorksY; Pw.dir = uint8(Pl->WorksTurn); Pw.target = SawKind >= 0 ? WorksKindsV[SawKind].CoreKind : 1; }
		if (SawKind >= 0 && !RouteStation && Pl && C.test(Pw).ok)
		{
			// round 2: the sawmill at the end of the planned line
			Gd.bGhost = true; Gd.GhostKind = int32(Pw.target); Gd.GhostX = Pw.x; Gd.GhostY = Pw.y; Gd.GhostTurn = Pw.dir; Gd.GhostTiles = Pl->Works; Gd.GhostStation = 0;
			Gd.GoTo = FWbFirstImpl::TileWorld(Game, (Pl->Works.Min.X + Pl->Works.Max.X) * 0.5, (Pl->Works.Min.Y + Pl->Works.Max.Y) * 0.5); Gd.bGoTo = true;
		}
		else if (SawKind >= 0) { Ghost(SawKind, RouteStation, Near); }
		Present(TEXT("works"));
		return;
	}
	if (!bSawServed)
	{
		Gd.Step = TEXT("serve_works"); Gd.Button = TEXT("tool_station");
		// (3b: on a map with works on it, the start sawmill of the map: the pin shows it)
		if (const FWbSite* S = StartWorksS && !StartWorksS->bServed ? StartWorksS : Nearest([SawKind](const FWbSite& X) { return X.Kind == EWbSiteKind::Works && X.WorksKind == SawKind && !X.bServed; }))
		{
			SiteRing(*S, TEXT("works"));
			// round 2: a ghost of its station: the plan's when the sawmill stands where the plan has it, else beside it,
			// in line with the camp's station when it can be
			bool bShown = false;
			if (Pl && Pl->Works == S->Tiles) { bShown = CmdGhost(TEXT("station"), FWbFirstImpl::StationCmd(Pl->B, Pl->Axis), Pl->B); }
			FIntRect Sr; int32 Ax = 0;
			if (!bShown && FWbFirstImpl::StationBeside(Game, *this, S->Tiles, bCampStRect ? &CampStRect : nullptr, CampStAxis, Sr, Ax)) { CmdGhost(TEXT("station"), FWbFirstImpl::StationCmd(Sr, Ax), Sr); }
		}
		Present(TEXT("works_station"));
		return;
	}
	// round 3: the steel chain: after the works' station, the iron's own station by the ironworks
	if (!bCampServed && bSteel)
	{
		// the iron's own station: a ghost by the ironworks on free land (off its busy line)
		Gd.Step = TEXT("serve_camp"); Gd.Button = TEXT("tool_station");
		if (const FWbSite* S = Nearest([&IsSrc](const FWbSite& X) { return IsSrc(X) && !X.bDormant; }))
		{
			SiteRing(*S, TEXT("works"));
			FIntRect Sr; int32 Ax = 0;
			if (FWbFirstImpl::StationByCamp(Game, S->Tiles, Sr, Ax)) { CmdGhost(TEXT("station"), FWbFirstImpl::StationCmd(Sr, Ax), Sr); }
		}
		Present(TEXT("camp_station"));
		return;
	}
	// round 2: the line between the camp's station and the sawmill's: a ghost of it when the two stand in line, else a
	// dotted line between their nearest ends (it builds nothing; the track tool lays it)
	const FWbSite* WorksSt = Nearest([Logs](const FWbSite& X) { return X.Kind == EWbSiteKind::Station && X.TakesGoods.Contains(Logs); });
	if (CampSt && WorksSt && CampSt != WorksSt && !LogTrain)
	{
		const uint64 Key = (uint64(CampSt->Id) << 32) | WorksSt->Id;
		if (Key != St.LinkKey || C.revision() != St.LinkRev) { St.LinkKey = Key; St.LinkRev = C.revision(); St.bLinked = FWbFirstImpl::Joined(C, CampSt->Id, WorksSt->Id); }
		if (!St.bLinked)
		{
			Gd.Step = TEXT("lay_track"); Gd.Button = TEXT("tool_track");
			SiteRing(*CampSt, TEXT("station")); SiteRing(*WorksSt, TEXT("station"));
			FIntRect Ra, Rb; int32 Aa = 0, Ab = 0;
			if (FWbFirstImpl::StationRect(C, CampSt->Id, Ra) && FWbFirstImpl::StationRect(C, WorksSt->Id, Rb))
			{
				{ const wbg::StationView V = C.station_view(CampSt->Id); Aa = V.tiles.empty() ? 0 : V.tiles[0].axis; }
				{ const wbg::StationView V = C.station_view(WorksSt->Id); Ab = V.tiles.empty() ? 0 : V.tiles[0].axis; }
				bool bLine = false;
				// step 3: a station of several tracks (the ironworks' of the first age) is in line with a one-track station
				// on any of its rows
				auto RowOf = [](const FIntRect& P, const FIntRect& Q, int32 Axis, int32& Out)
				{
					const int32 Pa = Axis == 0 ? P.Min.Y : P.Min.X, Pb = Axis == 0 ? P.Max.Y : P.Max.X, Qa = Axis == 0 ? Q.Min.Y : Q.Min.X, Qb = Axis == 0 ? Q.Max.Y : Q.Max.X;
					if (Qb - Qa == 1 && Qa >= Pa && Qa < Pb) { Out = Qa; return true; }
					if (Pb - Pa == 1 && Pa >= Qa && Pa < Qb) { Out = Pa; return true; }
					return false;
				};
				int32 Row = 0;
				if (Aa == Ab && Aa == 0 && RowOf(Ra, Rb, 0, Row))
				{
					const bool bAWest = Ra.Max.X <= Rb.Min.X;
					const int32 X0 = bAWest ? Ra.Max.X : Rb.Max.X, X1 = bAWest ? Rb.Min.X - 1 : Ra.Min.X - 1;
					if (X1 >= X0) { bLine = CmdGhost(TEXT("track"), FWbFirstImpl::TrackCmd(FIntPoint(X0, Row), FIntPoint(X1, Row), 0), FIntRect(X0, Row, X1 + 1, Row + 1)); }
				}
				else if (Aa == Ab && Aa == 1 && RowOf(Ra, Rb, 1, Row))
				{
					const bool bASouth = Ra.Max.Y <= Rb.Min.Y;
					const int32 Y0 = bASouth ? Ra.Max.Y : Rb.Max.Y, Y1 = bASouth ? Rb.Min.Y - 1 : Ra.Min.Y - 1;
					if (Y1 >= Y0) { bLine = CmdGhost(TEXT("track"), FWbFirstImpl::TrackCmd(FIntPoint(Row, Y0), FIntPoint(Row, Y1), 1), FIntRect(Row, Y0, Row + 1, Y1 + 1)); }
				}
				if (!bLine)
				{
					// the two nearest ends (the middle of the tile beyond each end of a platform, along its axis)
					auto Ends = [](const FIntRect& Rr, int32 Ax) -> TArray<FVector2D>
					{
						if (Ax == 0) { const double Y = (Rr.Min.Y + Rr.Max.Y) * 0.5; return { FVector2D(Rr.Min.X - 0.5, Y), FVector2D(Rr.Max.X + 0.5, Y) }; }
						const double X = (Rr.Min.X + Rr.Max.X) * 0.5; return { FVector2D(X, Rr.Min.Y - 0.5), FVector2D(X, Rr.Max.Y + 0.5) };
					};
					// round 3: every pair of ends, nearest first; the dotted way takes the first pair a way can be laid
					// between (an end where another line already leaves is passed over)
					TArray<TPair<double, TPair<FVector2D, FVector2D>>> Pairs;
					for (const FVector2D& Ea : Ends(Ra, Aa)) { for (const FVector2D& Eb : Ends(Rb, Ab)) { Pairs.Add(TPair<double, TPair<FVector2D, FVector2D>>(FVector2D::Distance(Ea, Eb), TPair<FVector2D, FVector2D>(Ea, Eb))); } }
					Pairs.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
					if (Pairs.Num()) { Gd.HintA = Pairs[0].Value.Key; Gd.HintB = Pairs[0].Value.Value; }
					Gd.bHintLine = true;
					// step 3 round 2 (the newcomer's finding 2): the dotted way is a ghost too: the straight runs and curves
					// between the two ends, found once a map change, built by one click on the dots
					const uint64 Hk = (uint64(CampSt->Id) << 32) | WorksSt->Id;
					// 3b: the player lays the way himself, in several drags: on a change of the map the pieces already laid
					// drop off the way and the rest stays (planned again only when the rest no longer fits)
					if (Hk == St.HintKey && C.revision() != St.HintRev && St.HintCmds.Num() > 0)
					{
						auto Laid = [&C](const wbg::Cmd& X)
						{
							const int32 Dx = FMath::Sign(X.x1 - X.x), Dy = FMath::Sign(X.y1 - X.y), N = FMath::Max(FMath::Abs(X.x1 - X.x), FMath::Abs(X.y1 - X.y));
							for (int32 k = 0; k <= N; ++k) { if (!(C.tile(X.x + Dx * k, X.y + Dy * k).pieces & (1 << X.piece))) { return false; } }
							return true;
						};
						TArray<wbg::Cmd> Rest;
						bool bFits = true;
						for (const wbg::Cmd& X : St.HintCmds)
						{
							if (Laid(X)) { continue; }
							// a run laid in part: its tiles still bare, one by one
							const int32 Dx = FMath::Sign(X.x1 - X.x), Dy = FMath::Sign(X.y1 - X.y), N = FMath::Max(FMath::Abs(X.x1 - X.x), FMath::Abs(X.y1 - X.y));
							int32 k0 = -1;
							for (int32 k = 0; k <= N + 1; ++k)
							{
								const bool bBare = k <= N && !(C.tile(X.x + Dx * k, X.y + Dy * k).pieces & (1 << X.piece));
								if (bBare && k0 < 0) { k0 = k; }
								if (!bBare && k0 >= 0)
								{
									wbg::Cmd Y = X; Y.x = X.x + Dx * k0; Y.y = X.y + Dy * k0; Y.x1 = X.x + Dx * (k - 1); Y.y1 = X.y + Dy * (k - 1);
									const wbg::Result Ty = C.test(Y);
									if (!Ty.ok) { UE_LOG(LogWb, Display, TEXT("LogWb: the dotted way: the rest refused at (%d,%d)-(%d,%d) piece %d: %hs"), Y.x, Y.y, Y.x1, Y.y1, int32(Y.piece), Ty.key.c_str()); }
									bFits &= Ty.ok;
									Rest.Add(Y);
									k0 = -1;
								}
							}
						}
						if (bFits) { St.HintCmds = Rest; St.HintRev = C.revision(); }
					}
					if (Hk != St.HintKey || C.revision() != St.HintRev)
					{
						St.HintKey = Hk; St.HintRev = C.revision(); St.HintCmds.Reset();
						for (const auto& Pr : Pairs)
						{
							const FIntPoint Ta(FMath::FloorToInt(Pr.Value.Key.X), FMath::FloorToInt(Pr.Value.Key.Y)), Tb(FMath::FloorToInt(Pr.Value.Value.X), FMath::FloorToInt(Pr.Value.Value.Y));
							const int32 Da = Aa == 0 ? (Ta.X >= Ra.Max.X ? 1 : -1) : (Ta.Y >= Ra.Max.Y ? 1 : -1);
							const int32 Db = Ab == 0 ? (Tb.X >= Rb.Max.X ? 1 : -1) : (Tb.Y >= Rb.Max.Y ? 1 : -1);
							St.HintCmds.Reset();
							if (FWbFirstImpl::PathCmds(C, Ta, Aa, Da, Tb, Ab, Db, St.HintCmds) && St.HintCmds.Num() > 0) { St.HintA = Pr.Value.Key; St.HintB = Pr.Value.Value; break; }
							St.HintCmds.Reset();
						}
						// round 3: no L or Z fits (the steel chain's iron line among the first age's lines): a searched way,
						// nearest pair first
						if (St.HintCmds.Num() == 0)
						{
							for (const auto& Pr : Pairs)
							{
								const FIntPoint Ta(FMath::FloorToInt(Pr.Value.Key.X), FMath::FloorToInt(Pr.Value.Key.Y)), Tb(FMath::FloorToInt(Pr.Value.Value.X), FMath::FloorToInt(Pr.Value.Value.Y));
								const int32 Da = Aa == 0 ? (Ta.X >= Ra.Max.X ? 1 : -1) : (Ta.Y >= Ra.Max.Y ? 1 : -1);
								const int32 Db = Ab == 0 ? (Tb.X >= Rb.Max.X ? 1 : -1) : (Tb.Y >= Rb.Max.Y ? 1 : -1);
								if (FWbFirstImpl::SearchCmds(C, Ta, Aa, Da, Tb, Ab, Db, St.HintCmds)) { St.HintA = Pr.Value.Key; St.HintB = Pr.Value.Value; break; }
								St.HintCmds.Reset();
							}
						}
					}
					if (St.HintCmds.Num() > 0) { Gd.HintA = St.HintA; Gd.HintB = St.HintB; }
					else if (St.HintRev == C.revision()) { static uint64 LoggedRev = 0; if (LoggedRev != C.revision()) { LoggedRev = C.revision(); UE_LOG(LogWb, Display, TEXT("LogWb: the dotted way: none found between the two stations (%d end pairs)"), Pairs.Num()); } }
					Gd.HintCmds.Reset();
					for (const wbg::Cmd& X : St.HintCmds) { FWbGuideCmd G; G.Kind = int32(X.kind); G.X = X.x; G.Y = X.y; G.X1 = X.x1; G.Y1 = X.y1; G.Piece = X.piece; Gd.HintCmds.Add(G); }
				}
			}
			Present(TEXT("train"));
			return;
		}
	}
	// step 3: the steel line joins the ironworks' line, where the coal trains run: without signals the trains meet and
	// crash (TTD's rule, the player's own signals of the first age). Once the line stands, the signal tool's helper,
	// ringed at the junction: one click places what it suggests there
	// (round 3: the iron's line is its own now, off the busy line: no junction to signal; kept for a line the player
	// joined to the ironworks' station by hand, which OwnIronSt never takes)
	if (false && bSteel && Pl && CampSt && WorksSt && FWbFirstImpl::Joined(C, CampSt->Id, WorksSt->Id))
	{
		bool bSignals = false;
		for (int32 Dy = -4; Dy <= 4 && !bSignals; ++Dy) { for (int32 Dx = -4; Dx <= 4 && !bSignals; ++Dx) { bSignals = !C.signals_on(Pl->L0.X + Dx, Pl->L0.Y + Dy).empty(); } }
		if (!bSignals)
		{
			Gd.Step = TEXT("signal_line"); Gd.Button = TEXT("tool_signal"); Gd.Tile = TEXT("sig_suggest");
			FWbGuideRing Rg; Rg.Kind = TEXT("track"); Rg.Picture = TEXT("pic_suggest"); Rg.Tiles = FIntRect(Pl->L0 - FIntPoint(1, 1), Pl->L0 + FIntPoint(2, 2));
			Rg.World = FWbFirstImpl::TileWorld(Game, Pl->L0.X + 0.5, Pl->L0.Y + 0.5); Rg.RadiusUU = 900.0f;
			Gd.Rings.Add(Rg);
			Gd.GoTo = Rg.World; Gd.bGoTo = true;
			Present(TEXT("train"));
			return;
		}
	}
	// step 3: the line's depot: in the first chain any depot; in the brick chain one near the line (the first age's
	// depots stand on other lines)
	const wbg::DepotView* LineDepot = Ds.empty() ? nullptr : &Ds[0];
	if (bLater)
	{
		LineDepot = nullptr;
		FIntRect Area = bCampStRect ? CampStRect : FIntRect();
		FIntRect Rw;
		// (the steel chain's train starts at the ironworks' station: its depot is one by there; the works' station may be far)
		if (!bSteel && WorksSt && FWbFirstImpl::StationRect(C, WorksSt->Id, Rw)) { if (bCampStRect) { Area.Union(Rw); } else { Area = Rw; } }
		Area = FIntRect(Area.Min - FIntPoint(3, 3), Area.Max + FIntPoint(3, 3));
		for (const wbg::DepotView& Dv : Ds) { if (Area.Contains(FIntPoint(Dv.x, Dv.y))) { LineDepot = &Dv; break; } }
		// the engine to give wagons to: one standing in the line's depot (an idle engine of the first age elsewhere is not it)
		AnyEngine = nullptr;
		if (LineDepot) { for (const wbg::TrainInfo& I : Infos) { if (I.has_engine && I.depot == LineDepot->id && FreeEngine(I) && !AnyEngine) { AnyEngine = &I; } } }
		if (LogTrain) { AnyEngine = LogTrain; }     // the chain's own train, wherever it runs now
	}
	if (!LineDepot)
	{
		Gd.Step = TEXT("build_depot"); Gd.Button = TEXT("tool_depot");
		// round 2: a ghost of the depot beside the line (the plan's, else beside straight track near the camp's station)
		bool bShown = false;
		if (Pl && C.test(FWbFirstImpl::DepotCmd(Pl->Depot, Pl->DepotExit)).pieces_added.size() > 0) { bShown = CmdGhost(TEXT("depot"), FWbFirstImpl::DepotCmd(Pl->Depot, Pl->DepotExit), FIntRect(Pl->Depot, Pl->Depot + FIntPoint(1, 1))); }
		if (!bShown && bCampStRect)
		{
			FIntRect Area = CampStRect;
			FIntRect Rb;
			if (WorksSt && FWbFirstImpl::StationRect(C, WorksSt->Id, Rb)) { Area.Union(Rb); }
			Area = FIntRect(Area.Min - FIntPoint(2, 2), Area.Max + FIntPoint(2, 2));
			const uint64 Key = (uint64(Area.Min.X) << 48) ^ (uint64(Area.Min.Y) << 32) ^ (uint64(Area.Max.X) << 16) ^ uint64(Area.Max.Y);
			if (Key != St.DepotKey || C.revision() != St.DepotRev) { St.DepotKey = Key; St.DepotRev = C.revision(); St.bDepotOk = FWbFirstImpl::DepotBeside(Game, Area, CampStRect.Min, St.DepotAt, St.DepotExitAt); }
			if (St.bDepotOk) { CmdGhost(TEXT("depot"), FWbFirstImpl::DepotCmd(St.DepotAt, St.DepotExitAt), FIntRect(St.DepotAt, St.DepotAt + FIntPoint(1, 1))); }
		}
		Present(TEXT("train"));
		return;
	}
	if (!AnyEngine)
	{
		Gd.Step = TEXT("buy_train"); Gd.Glow.Add(TEXT("depot_new"));
		// step 3 round 2 (the second tester's moment 1): the engine the stock can pay for now, the tank engine first;
		// none: the tank engine, and the good it lacks named (its well on the tray pulses red, Ui/WbStock.cpp)
		{
			int32 Pay = -1;
			for (const FWbVehicleInfo& V : VehiclesV)
			{
				if (Pay >= 0 || !V.bEngine || V.bLocked || !V.bInAge || wbg::is_tender(wbg::VehicleKind(V.Kind))) { continue; }
				const FWbCost Cv = VehicleCost(V.Kind);
				if (!Cv.bLocked && Cv.bAffordable) { Pay = V.Kind; }
			}
			Gd.Glow.Add(FName(*FString::Printf(TEXT("buy_%d"), Pay >= 0 ? Pay : 0)));
			if (Pay < 0) { const FWbCost C0 = VehicleCost(0); if (C0.Missing.Num() > 0) { if (const FWbGood* Gs = Good(C0.Missing[0].Good)) { Gd.Good = Gs->Picture; ShortGoodV = C0.Missing[0].Good; } } }
		}
		const bool bDepotOpen = Game->Panel == EWbPanel::Depot;
		if (!bDepotOpen) { DepotRing(*LineDepot); }
		Present(TEXT("train"));
		return;
	}
	if (!LogTrain)
	{
		// an engine without log wagons: wagons from the depot (it must stand in one)
		const uint8 Wk = FWbFirstImpl::WagonFor(*this, Logs);
		const wbg::TrainInfo& E = *AnyEngine;
		Gd.Train = E.id;
		if (E.depot)
		{
			Gd.Step = TEXT("add_wagons"); Gd.Glow.Add(TEXT("depot_new"));
			if (Wk != 0xFF) { Gd.Glow.Add(FName(*FString::Printf(TEXT("buy_%d"), int32(Wk)))); }
			for (const wbg::DepotView& Dv : Ds) { if (Dv.id == E.depot && Game->Panel != EWbPanel::Depot) { DepotRing(Dv); } }
		}
		else { Gd.Step = TEXT("cure_to_depot"); Gd.Button = TEXT("trains"); Gd.Glow.Add(TEXT("train_depot")); TrainRing(E.id); }
		Present(TEXT("train"));
		return;
	}
	Gd.Train = LogTrain->id;
	if (C.orders(LogTrain->id).size() < 2)
	{
		Gd.Step = TEXT("set_orders"); Gd.Glow.Add(TEXT("order_add")); Gd.Glow.Add(TEXT("depot_open"));
		const bool bOpen = Game->Panel == EWbPanel::Train && Game->PanelId == LogTrain->id;
		if (!bOpen) { Gd.Button = TEXT("trains"); TrainRing(LogTrain->id); }
		// the two stations it should call at: the camp's and the sawmill's
		if (CampSt) { SiteRing(*CampSt, TEXT("station")); }     // round 3: the chain's own stations (the steel chain's iron station is its own)
		else if (const FWbSite* S = Nearest([Logs](const FWbSite& X) { return X.Kind == EWbSiteKind::Station && X.GivesGoods.Contains(Logs); })) { SiteRing(*S, TEXT("station")); }
		if (WorksSt) { SiteRing(*WorksSt, TEXT("station")); }
		else if (const FWbSite* S = Nearest([Logs](const FWbSite& X) { return X.Kind == EWbSiteKind::Station && X.TakesGoods.Contains(Logs); })) { SiteRing(*S, TEXT("station")); }
		Present(TEXT("train"));
		return;
	}
	// s3b-game-c (the clay line after the turn: the guide flipped between "lay track" and the wait every few seconds, the
	// Track button pinned and unpinned): a train's "no way" goes on and off as it passes its decision points; the lead
	// changes only once the new state has held for a few seconds
	bool bLostLead = false;
	{
		// (a train first seen, or one not yet started, has its way: only a started train turns lost, also one stuck in its depot)
		const bool bLostNow = !LogTrain->stopped && (LogTrain->lost || LogTrain->status == wbg::TrainStatus::NoWay);
		const double Tn = FPlatformTime::Seconds();
		if (St.LostTrain != LogTrain->id) { St.LostTrain = LogTrain->id; St.bLostShown = false; St.LostFlipAt = 0.0; }
		if (bLostNow != St.bLostShown)
		{
			if (St.LostFlipAt <= 0.0) { St.LostFlipAt = Tn; }
			if (Tn - St.LostFlipAt >= FWbTune::Get().F(TEXT("guide.lost_hold_s"), 6.0f)) { St.bLostShown = bLostNow; St.LostFlipAt = 0.0; }
		}
		else { St.LostFlipAt = 0.0; }
		bLostLead = St.bLostShown;
	}
	if (bLostLead)
	{
		// no way between its stations: track
		Gd.Step = TEXT("lay_track"); Gd.Button = TEXT("tool_track");
		// still in its depot: the depot's doors are what the track must reach first (TTD: track to the depot by hand)
		if (LogTrain->depot) { for (const wbg::DepotView& Dv : Ds) { if (Dv.id == LogTrain->depot) { DepotRing(Dv); } } }
		for (const wbg::Order& O : C.orders(LogTrain->id)) { if (O.kind == wbg::OrderKind::Station) { if (const FWbSite* S = Site(EWbSiteKind::Station, O.target)) { if (Gd.Rings.Num() < 2) { SiteRing(*S, TEXT("station")); } } } }
		Present(TEXT("train"));
		return;
	}
	if (LogTrain->stopped)
	{
		Gd.Step = TEXT("start_train"); Gd.Glow.Add(TEXT("depot_go")); Gd.Glow.Add(TEXT("train_go"));
		if (LogTrain->depot) { for (const wbg::DepotView& Dv : Ds) { if (Dv.id == LogTrain->depot && Game->Panel != EWbPanel::Depot) { DepotRing(Dv); } } }
		else { TrainRing(LogTrain->id); }
		Present(TEXT("train"));
		return;
	}
	// step 3 (3b, M14's open point): the steel chain's second arm: coal by a coal line of its own for the steelworks (a
	// train sets down all its coal at the first station that takes it: a stop added to a running coal train that calls
	// at the ironworks first brought none, M14 made no steel). A coal pit's own station, the way to the steelworks'
	// station, a depot by the pit's station, an engine with coal wagons, its two stops, its start.
	if (bSteel)
	{
		const FWbSite* Sw = Nearest([](const FWbSite& X) { return X.Kind == EWbSiteKind::Works && X.KindId == TEXT("steelworks"); });
		const int32 CoalG = GoodIndex(TEXT("coal"));
		if (Sw && WorksSt && Sw->Lacks.Contains(CoalG))
		{
			Gd.Good = TEXT("good_coal");
			const FVector2D SwMid((Sw->Tiles.Min.X + Sw->Tiles.Max.X) * 0.5, (Sw->Tiles.Min.Y + Sw->Tiles.Max.Y) * 0.5);
			auto CallsAt = [&C](uint32 Train, uint32 St) { for (const wbg::Order& O : C.orders(Train)) { if (O.kind == wbg::OrderKind::Station && O.target == St) { return true; } } return false; };
			auto CarriesCoal = [&](const wbg::TrainInfo& I) { for (wbg::VehicleKind K : I.vehicles) { uint8 G = 0; int32 Cap = 0; if (C.vehicle_carries_now(K, G, Cap) && int32(G) == CoalG) { return true; } } return false; };
			// the coal station of the steelworks' own line: gives coal, and every train calling there calls at the steelworks too
			const FWbSite* Cs = nullptr; double Cd = 1e30;
			for (const FWbSite& X : SitesV)
			{
				if (X.Kind != EWbSiteKind::Station || !X.GivesGoods.Contains(CoalG) || &X == WorksSt) { continue; }
				bool bOwn = true;
				for (uint32 T : C.trains_calling_at(X.Id)) { bOwn &= CallsAt(T, WorksSt->Id); }
				if (!bOwn) { continue; }
				const double Dd = FVector2D::Distance(FVector2D((X.Tiles.Min.X + X.Tiles.Max.X) * 0.5, (X.Tiles.Min.Y + X.Tiles.Max.Y) * 0.5), SwMid);
				if (Dd < Cd) { Cd = Dd; Cs = &X; }
			}
			if (!Cs)
			{
				// a station of its own at the coal pit nearest the steelworks (a pit's pile goes to every station reaching it in turn)
				Gd.Step = TEXT("serve_pit"); Gd.Button = TEXT("tool_station");
				const FWbSite* Pit = nullptr; double Pd = 1e30;
				for (const FWbSite& X : SitesV)
				{
					if (X.Kind != EWbSiteKind::Source || X.bDormant || !X.Outputs.ContainsByPredicate([CoalG](const FWbGoodCount& G) { return G.Good == CoalG; })) { continue; }
					const double Dd = FVector2D::Distance(FVector2D((X.Tiles.Min.X + X.Tiles.Max.X) * 0.5, (X.Tiles.Min.Y + X.Tiles.Max.Y) * 0.5), SwMid);
					if (Dd < Pd) { Pd = Dd; Pit = &X; }
				}
				if (Pit)
				{
					SiteRing(*Pit, TEXT("source"));
					FIntRect Sr; int32 Ax = 0;
					if (FWbFirstImpl::StationByCamp(Game, Pit->Tiles, Sr, Ax, &SwMid)) { CmdGhost(TEXT("station"), FWbFirstImpl::StationCmd(Sr, Ax), Sr); }
				}
				Present(TEXT("coal"));
				return;
			}
			if (!FWbFirstImpl::Joined(C, Cs->Id, WorksSt->Id))
			{
				Gd.Step = TEXT("lay_track"); Gd.Button = TEXT("tool_track");
				SiteRing(*Cs, TEXT("station")); SiteRing(*WorksSt, TEXT("station"));
				const uint64 Key = (uint64(Cs->Id) << 32) | WorksSt->Id;
				if (Key != St.CoalWayKey || C.revision() != St.CoalWayRev) { St.CoalWayKey = Key; St.CoalWayRev = C.revision(); FWbFirstImpl::WayBetween(C, Cs->Id, WorksSt->Id, St.CoalWay); }
				Gd.HintCmds.Reset();
				for (const wbg::Cmd& X : St.CoalWay) { FWbGuideCmd G; G.Kind = int32(X.kind); G.X = X.x; G.Y = X.y; G.X1 = X.x1; G.Y1 = X.y1; G.Piece = X.piece; Gd.HintCmds.Add(G); }
				Gd.bHintLine = Gd.HintCmds.Num() > 0;
				if (Gd.bHintLine) { Gd.HintA = FVector2D(St.CoalWay[0].x + 0.5, St.CoalWay[0].y + 0.5); Gd.HintB = FVector2D(St.CoalWay.Last().x1 + 0.5, St.CoalWay.Last().y1 + 0.5); }
				Present(TEXT("coal"));
				return;
			}
			FIntRect CsR;
			FWbFirstImpl::StationRect(C, Cs->Id, CsR);
			const FIntRect Area(CsR.Min - FIntPoint(3, 3), CsR.Max + FIntPoint(3, 3));
			const wbg::DepotView* Dep = nullptr;
			for (const wbg::DepotView& Dv : Ds) { if (Area.Contains(FIntPoint(Dv.x, Dv.y))) { Dep = &Dv; break; } }
			if (!Dep)
			{
				Gd.Step = TEXT("build_depot"); Gd.Button = TEXT("tool_depot");
				FIntPoint At; int32 Exit = 0;
				if (FWbFirstImpl::DepotBeside(Game, Area, (CsR.Min + CsR.Max) / 2, At, Exit)) { CmdGhost(TEXT("depot"), FWbFirstImpl::DepotCmd(At, Exit), FIntRect(At, At + FIntPoint(1, 1))); }
				else { SiteRing(*Cs, TEXT("station")); }
				Present(TEXT("coal"));
				return;
			}
			// the coal train of this line
			const wbg::TrainInfo* Ct = nullptr;
			for (const wbg::TrainInfo& I : Infos) { if (I.has_engine && CarriesCoal(I) && CallsAt(I.id, Cs->Id) && CallsAt(I.id, WorksSt->Id)) { Ct = &I; } }
			if (!Ct)
			{
				const wbg::TrainInfo* E = nullptr;
				for (const wbg::TrainInfo& I : Infos) { if (I.has_engine && I.depot == Dep->id && !E) { E = &I; } }
				if (!E)
				{
					Gd.Step = TEXT("coal_train"); Gd.Glow.Add(TEXT("depot_new")); Gd.Glow.Add(TEXT("buy_0"));
					if (Game->Panel != EWbPanel::Depot) { DepotRing(*Dep); }
				}
				else if (!CarriesCoal(*E))
				{
					Gd.Step = TEXT("add_wagons"); Gd.Train = E->id; Gd.Glow.Add(TEXT("depot_new"));
					const uint8 Wk = FWbFirstImpl::WagonFor(*this, CoalG);
					if (Wk != 0xFF) { Gd.Glow.Add(FName(*FString::Printf(TEXT("buy_%d"), int32(Wk)))); }
					if (Game->Panel != EWbPanel::Depot) { DepotRing(*Dep); }
				}
				else
				{
					Gd.Step = TEXT("set_orders"); Gd.Train = E->id; Gd.Glow.Add(TEXT("order_add")); Gd.Glow.Add(TEXT("depot_open"));
					SiteRing(*Cs, TEXT("station")); SiteRing(*WorksSt, TEXT("station"));
				}
				Present(TEXT("coal"));
				return;
			}
			if (Ct->stopped)
			{
				Gd.Step = TEXT("start_train"); Gd.Train = Ct->id; Gd.Glow.Add(TEXT("depot_go")); Gd.Glow.Add(TEXT("train_go"));
				if (Ct->depot && Game->Panel != EWbPanel::Depot) { DepotRing(*Dep); }
				Present(TEXT("coal"));
				return;
			}
			// the coal is on its way
			Gd.Step = TEXT("feed_steelworks_coal");
			Present(TEXT("coal"));
			return;
		}
	}
	// all there: the logs are on their way; the timber link is the present one (no button: the train does it)
	Gd.Step = TEXT("first_wait"); Present(TEXT("timber"));
	// step 3 round 2 (the newcomer's finding 10): Fast glows once, while the first train makes its first trip
	if (Game->GetSpeed() >= 4) { St.bFastSeen = true; }
	if (!St.bFastSeen) { Gd.Glow.Add(TEXT("speed_4")); }
	FVector Ep;
	if (Game->GetTrains() && Game->GetTrains()->EnginePos(LogTrain->id, Ep)) { Gd.GoTo = Ep; Gd.bGoTo = true; }
	(void)Camp;
}

bool FWbChain::StationGhostByTown(const FWbTown& T, FWbGuide& Gd) const
{
	if (!Game) { return false; }
	FIntRect Sr; int32 Ax = 0;
	if (!FWbFirstImpl::StationByCamp(Game, T.Tiles, Sr, Ax)) { return false; }
	const wbg::Cmd Cm = FWbFirstImpl::StationCmd(Sr, Ax);
	if (!Game->Core().test(Cm).ok) { return false; }
	Gd.CmdGhost = TEXT("station"); Gd.CmdKind = int32(Cm.kind); Gd.CmdX = Cm.x; Gd.CmdY = Cm.y; Gd.CmdX1 = Cm.x1; Gd.CmdY1 = Cm.y1; Gd.CmdDir = Cm.dir; Gd.CmdPiece = Cm.piece;
	Gd.CmdTiles = Sr;
	Gd.GoTo = FWbFirstImpl::TileWorld(Game, (Sr.Min.X + Sr.Max.X) * 0.5, (Sr.Min.Y + Sr.Max.Y) * 0.5); Gd.bGoTo = true;
	return true;
}

bool FWbChain::GhostWorks(int32 KindIndex, uint32 Station, const FIntRect& Near, FWbGuide& Gd)
{
	// step 3: the guide's ghost of a works for the age's steps (the steelworks beside a coal line's far station, or a
	// short line off from the ironworks' station), found again only when what it is for or the map changed
	if (!FirstState.IsValid()) { FirstState = MakeShared<FWbFirstState>(); }
	FWbFirstState& St = *FirstState;
	if (!Game || !WorksKindsV.IsValidIndex(KindIndex)) { return false; }
	const FWbWorksKind& K = WorksKindsV[KindIndex];
	const int32 OnlyTurn = FWbTune::Get().F(TEXT("guide.leads"), 0.0f) < 0.5f ? (Game->Tools().WorksTurn & 1) : -1;     // s3c-c: as above
	const uint64 Key = (uint64(Station) << 32) ^ (uint64(uint32(KindIndex)) << 24) ^ uint64(uint32(Near.Min.X * 1024 + Near.Min.Y)) ^ 0x5733ull ^ (uint64(OnlyTurn + 1) << 60);
	const uint64 Rev = Game->Core().revision();
	const double Now = FPlatformTime::Seconds();
	if (Key != St.GhostKey || (Rev != St.GhostRev && Now - St.GhostAt > 0.5))
	{
		St.GhostKey = Key; St.GhostRev = Rev; St.GhostAt = Now;
		St.bGhostOk = FWbFirstImpl::FindWorksSite(Game, *this, Station, Near, K, St.Gx, St.Gy, St.Gt, St.GTiles, OnlyTurn);
	}
	if (!St.bGhostOk) { return false; }
	Gd.bGhost = true; Gd.GhostKind = K.CoreKind; Gd.GhostX = St.Gx; Gd.GhostY = St.Gy; Gd.GhostTurn = St.Gt; Gd.GhostTiles = St.GTiles; Gd.GhostStation = Station;
	Gd.GoTo = FWbFirstImpl::TileWorld(Game, (St.GTiles.Min.X + St.GTiles.Max.X) * 0.5, (St.GTiles.Min.Y + St.GTiles.Max.Y) * 0.5); Gd.bGoTo = true;
	return true;
}

bool FWbChain::ActionFirst(const FString& Id)
{
	if (!Game) { return false; }
	if (Id == TEXT("guide_go"))
	{
		// "go there": the camera to the present step's place; step 3 round 2: while a new clay pit's mark stands at the
		// screen's edge (the turn's rings), to the nearest of them
		if (Game->GetRig() && FPlatformTime::Seconds() - Game->Hud().TurnPitGoAt < 0.5) { Game->GetRig()->Target().Focus.X = Game->Hud().TurnPitGo.X; Game->GetRig()->Target().Focus.Y = Game->Hud().TurnPitGo.Y; }
		else if (GuideV.bGoTo && Game->GetRig()) { Game->GetRig()->Target().Focus.X = GuideV.GoTo.X; Game->GetRig()->Target().Focus.Y = GuideV.GoTo.Y; }
		return true;
	}
	if (Id.StartsWith(TEXT("badge_station_")))
	{
		// step 3 round 2 (the newcomer's finding 6): the + on a works' "No station in reach" mark starts the Station tool;
		// when the guide's station ghost is for that place, the camera goes to it (the tool then snaps onto it)
		FWbTools& T = Game->Tools();
		if (T.IsRemove()) { T.SetRemove(false); }
		if (T.GetTool() != EWbTool::Station) { T.SetTool(EWbTool::Station); }
		FillGuide();
		if (GuideFullV.CmdKind == int32(wbg::CmdKind::BuildStation) && GuideFullV.bGoTo && Game->GetRig()) { Game->GetRig()->Target().Focus.X = GuideFullV.GoTo.X; Game->GetRig()->Target().Focus.Y = GuideFullV.GoTo.Y; }     // s3c-c: a click's answer reads the full guide
		return true;
	}
	if (Id == TEXT("hint_build"))
	{
		// step 3 round 2: one click on the dotted way builds its runs and curves (it stops at the first the core refuses)
		FWbTools& T = Game->Tools();
		for (const FWbGuideCmd& G : GuideV.HintCmds)
		{
			wbg::Cmd Cm; Cm.kind = wbg::CmdKind(G.Kind); Cm.x = G.X; Cm.y = G.Y; Cm.x1 = G.X1; Cm.y1 = G.Y1; Cm.piece = uint8(G.Piece);
			T.LastExec = Game->Exec(Cm); T.bLastExecOk = T.LastExec.ok; ++T.ExecCount;
			if (!T.LastExec.ok) { break; }
		}
		if (FirstState.IsValid()) { FirstState->HintRev = ~0ull; }
		Fill(); FillTroubles(); FillGuide();
		return true;
	}
	if (Id == TEXT("ghost_build"))
	{
		// one click on the ghost builds it: the Works tool's own command at the ghost's place; round 2: or the station,
		// the line or the depot the guide shows (the very command the tool would send)
		if (!GuideV.bGhost && GuideV.CmdKind == 0) { return true; }
		wbg::Cmd Cm; Cm.kind = wbg::CmdKind::PlaceWorks; Cm.x = GuideV.GhostX; Cm.y = GuideV.GhostY; Cm.dir = uint8(GuideV.GhostTurn); Cm.target = uint32(GuideV.GhostKind);
		if (!GuideV.bGhost) { Cm = wbg::Cmd(); Cm.kind = wbg::CmdKind(GuideV.CmdKind); Cm.x = GuideV.CmdX; Cm.y = GuideV.CmdY; Cm.x1 = GuideV.CmdX1; Cm.y1 = GuideV.CmdY1; Cm.dir = uint8(GuideV.CmdDir); Cm.piece = uint8(GuideV.CmdPiece); }
		FWbTools& T = Game->Tools();
		T.LastExec = Game->Exec(Cm);
		T.bLastExecOk = T.LastExec.ok;
		++T.ExecCount;
		T.RefusedAt = T.LastExec.ok ? -1e9 : FPlatformTime::Seconds();
		if (T.LastExec.ok && T.GetTool() == EWbTool::Works) { T.QuietTile = T.HoverTile; T.QuietReach = 3; }
		if (T.LastExec.ok && FirstState.IsValid()) { FirstState->GhostKey = ~0ull; }
		Fill();
		FillTroubles();     // a cure built: the alert goes at once, not on the next frame
		FillGuide();
		return true;
	}
	if (Id.StartsWith(TEXT("cure_")))
	{
		// a train's trouble: to its cure (the camera, the tool or the panel that holds it)
		const uint32 Train = uint32(FCString::Atoi(*Id.RightChop(5)));
		const FWbTrainTrouble* T = TroublesV.Find(Train);
		const wbg::TrainInfo I = Game->Core().train(Train);
		if (!I.id) { return true; }
		auto Look = [this](const FVector& P) { if (Game->GetRig()) { Game->GetRig()->Target().Focus.X = P.X; Game->GetRig()->Target().Focus.Y = P.Y; } };
		for (FWbNews& N : NewsV) { if (N.Kind == EWbNewsKind::TrainStuck && N.Train == Train) { N.bNew = false; } }
		if (!T || T->Kind == EWbTrouble::NoRoute) { Game->OpenPanel(EWbPanel::Train, Train); FVector Ep; if (Game->GetTrains() && Game->GetTrains()->EnginePos(Train, Ep)) { Look(Ep); } return true; }
		if (T->Kind == EWbTrouble::StuckGoods)
		{
			// the Works tool with the works that takes the good, the camera on its ghost beside the train's station
			if (WorksKindsV.IsValidIndex(T->CureWorksKind))
			{
				Game->Action(FName(*FString::Printf(TEXT("works_kind_%d"), T->CureWorksKind)));
				if (Game->Tools().GetTool() != EWbTool::Works) { Game->Tools().SetTool(EWbTool::Works); }
			}
			FillGuide();
			// s3c-c: the player clicked the news: the camera goes to the cure's place (the full guide knows it; the leads
			// are off what the screen shows, a click's answer is not a lead)
			if (GuideFullV.bGoTo) { Look(GuideFullV.GoTo); }
			return true;
		}
		// nothing to carry: the depot's buy tray with the right wagon, or the train's card with "to the depot"
		if (I.depot)
		{
			Game->OpenPanel(EWbPanel::Depot, I.depot);
			Game->DepotSel = Train; Game->bBuyList = true;
			const wbg::DepotView Dv = Game->Core().depot_view(I.depot);
			if (Dv.id) { Look(FWbFirstImpl::TileWorld(Game, Dv.x + 0.5, Dv.y + 0.5)); }
		}
		else { Game->OpenPanel(EWbPanel::Train, Train); FVector Ep; if (Game->GetTrains() && Game->GetTrains()->EnginePos(Train, Ep)) { Look(Ep); } }
		return true;
	}
	return false;
}

bool FWbChain::ScriptWay(uint32 StA, uint32 StB, FString& OutWhy)
{
	// 3d (scripts only): the line between two stations the guide would plan (FWbFirstImpl::WayBetween), built command by
	// command through the game's own Exec, as a drag of the track tool would be
	if (!Game) { OutWhy = TEXT("way: no game"); return false; }
	TArray<wbg::Cmd> Cmds;
	if (!FWbFirstImpl::WayBetween(Game->Core(), StA, StB, Cmds)) { OutWhy = TEXT("way: no way between those stations"); return false; }
	for (const wbg::Cmd& Cm : Cmds)
	{
		const wbg::Result R = Game->Exec(Cm);
		if (!R.ok) { OutWhy = FString::Printf(TEXT("way: refused: %s"), UTF8_TO_TCHAR(R.text.c_str())); return false; }
	}
	return true;
}
