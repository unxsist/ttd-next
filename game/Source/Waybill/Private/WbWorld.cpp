#include "WbWorld.h"
#include "WbAssets.h"
#include "WbFields.h"     // night-fields
#include "WbBuildFx.h"     // 2b: the growing towns
#include "WbChain.h"
#include "WbChainDraw.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTools.h"
#include "WbTownLife.h"     // night-life: the crossing gates in the preview
#include "WbTune.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "ProceduralMeshComponent.h"
#include "UObject/StrongObjectPtr.h"
#include "Misc/ScopeExit.h"

namespace
{
	// ---------------------------------------------------------------------------------------------------- the land

	/** As WbLand: the diagonal a tile's two triangles fold along (true: SW-NE). h: SW, SE, NW, NE. */
	bool SplitSwNe(const int32 h[4])
	{
		const int32 A = FMath::Abs(h[0] - h[3]), B = FMath::Abs(h[1] - h[2]);
		if (A != B) { return A < B; }
		return h[0] + h[3] >= h[1] + h[2];
	}

	/** As WbLand: the height on a tile at (u, v) in 0..1 from its corners, on its two flat triangles. */
	double TileHeight(const int32 h[4], double u, double v)
	{
		if (SplitSwNe(h))
		{
			if (u >= v) { return h[0] + (h[1] - h[0]) * u + (h[3] - h[1]) * v; }
			return h[0] + (h[3] - h[2]) * u + (h[2] - h[0]) * v;
		}
		if (u + v <= 1.0) { return h[0] + (h[1] - h[0]) * u + (h[2] - h[0]) * v; }
		return h[3] + (h[3] - h[2]) * (u - 1.0) + (h[3] - h[1]) * (v - 1.0);
	}

	/** A stable hash of a tile and a few numbers (drawing only). */
	uint32 Hash(int32 X, int32 Y, uint32 A = 0)
	{
		uint32 H = uint32(X) * 0x8DA6B343u ^ uint32(Y) * 0xD8163841u ^ A * 0xCB1AB31Fu;
		H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
		return H;
	}
	double Rand01(uint32 H) { return (H & 0xFFFFFF) / double(0xFFFFFF); }

	// ---- day nature-look (river drawing): smooth noise over the map (tiles), so a river's banks wander inside its tiles
	// and agree across tile edges ----
	double RvNoise(double X, double Y, uint32 Salt)
	{
		const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::FloorToInt32(Y);
		double U = X - X0, V = Y - Y0;
		U = U * U * (3.0 - 2.0 * U); V = V * V * (3.0 - 2.0 * V);
		auto C = [&](int32 Cx, int32 Cy) { return Rand01(Hash(Cx, Cy, Salt)); };
		return FMath::Lerp(FMath::Lerp(C(X0, Y0), C(X0 + 1, Y0), U), FMath::Lerp(C(X0, Y0 + 1), C(X0 + 1, Y0 + 1), U), V);
	}
	/** The distance to a river's centre line as the banks are drawn: the line's own distance (tiles) widened or narrowed
	 *  by the noise at the map position (Mx, My), never so much that a tile's edge away from the river dips. */
	double RiverWarp(double Draw, double Mx, double My)
	{
		const double Wander = FWbTune::Get().F(TEXT("river.wander"), 0.35f);
		const double N = RvNoise(Mx / 1.6 + 3.3, My / 1.6, 77u) * 0.8 + RvNoise(Mx / 0.7, My / 0.7 + 5.1, 78u) * 0.2;
		double S = 1.0 + Wander * (N - 0.5) * 2.0;
		S = FMath::Lerp(S, FMath::Min(S, 1.2), FMath::SmoothStep(0.3, 0.5, Draw));
		return Draw / FMath::Max(S, 0.5);
	}
	/** A gravel bar at the waterline there, 0..1. */
	double RiverBar(double Mx, double My) { return FMath::SmoothStep(0.62, 0.8, RvNoise(Mx / 1.3, My / 1.3 + 9.7, 79u)); }
	// ---- end day nature-look ----

	FColor Enc(const FLinearColor& C, float A) { return FColor(uint8(FMath::Clamp(C.R, 0.f, 1.f) * 255.f + 0.5f), uint8(FMath::Clamp(C.G, 0.f, 1.f) * 255.f + 0.5f), uint8(FMath::Clamp(C.B, 0.f, 1.f) * 255.f + 0.5f), uint8(FMath::Clamp(A, 0.f, 1.f) * 255.f + 0.5f)); }
	// The land's own colours as its material reads them (WbLand.cpp): grass, and the sand and mud of a bank.
	const FLinearColor Grass(0.118f, 0.205f, 0.052f);

	// Edges: 0 W, 1 E, 2 S, 3 N; their middles on the tile (u, v) and the tile across each.
	const FVector2D EdgeMid[4] = { FVector2D(0.0, 0.5), FVector2D(1.0, 0.5), FVector2D(0.5, 0.0), FVector2D(0.5, 1.0) };
	const FIntPoint EdgeStep[4] = { FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1) };
	int32 Opposite(int32 E) { return E ^ 1; }
	/** The map yaw (degrees counter-clockwise from east) of something facing out through edge E. */
	double EdgeYaw(int32 E) { static const double Y[4] = { 180.0, 0.0, 270.0, 90.0 }; return Y[E & 3]; }

	// ---------------------------------------------------------------------------------------------------- the strip

	/** A strip's centre line on one tile, in tile coordinates (u east, v north, 0..1): straight arms from the middle to
	 *  linked edges, or one quarter circle round a bend; arms meet with rounded inner corners (a smooth union). Lines
	 *  run along the flow (from where water comes in to where it leaves); roads do not care. */
	struct FStrip
	{
		int32 NumSeg = 0;
		FVector2D A[4], B[4];
		bool bArc = false;
		FVector2D ArcC;         // the corner the bend turns round
		double ArcSign = 1.0;   // tangent = sign x the left normal of (p - C)
		double Fillet = 0.12;

		static double SegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B)
		{
			const FVector2D Ab = B - A;
			const double T = FMath::Clamp(FVector2D::DotProduct(P - A, Ab) / FMath::Max(Ab.SizeSquared(), 1e-12), 0.0, 1.0);
			return FVector2D::Distance(P, A + Ab * T);
		}

		/** Distance (tiles) from P to the centre line, and the line's direction there (the flow). */
		double Dist(const FVector2D& P, FVector2D& OutDir) const
		{
			if (bArc)
			{
				const FVector2D R = P - ArcC;
				const double L = R.Size();
				OutDir = FVector2D(-R.Y, R.X) / FMath::Max(L, 1e-9) * ArcSign;
				return FMath::Abs(L - 0.5);
			}
			double Best = 1e9, Smooth = 1e9;
			for (int32 i = 0; i < NumSeg; ++i)
			{
				const double D = SegDist(P, A[i], B[i]);
				if (D < Best) { Best = D; OutDir = (B[i] - A[i]).GetSafeNormal(); }
				// polynomial smooth minimum: rounds the inner corners where arms meet
				if (Smooth > 1e8) { Smooth = D; }
				else
				{
					const double K = Fillet, Hh = FMath::Max(K - FMath::Abs(Smooth - D), 0.0) / K;
					Smooth = FMath::Min(Smooth, D) - Hh * Hh * K * 0.25;
				}
			}
			if (NumSeg == 0) { OutDir = FVector2D(1, 0); return FVector2D::Distance(P, FVector2D(0.5, 0.5)); }
			return FMath::Max(Smooth, 0.0);
		}

		/** Links: bit per edge. Out: the edge the flow leaves by (or 0xFF). DeadEnds: linked edges where the strip stops
		 *  short of the edge with a round end (it ends DeadEndAt from the middle). */
		static FStrip Make(uint8 Links, uint8 Out, double InFillet, uint8 DeadEnds = 0, double DeadEndAt = 0.3)
		{
			FStrip S;
			S.Fillet = InFillet;
			const FVector2D C(0.5, 0.5);
			int32 E[4], N = 0;
			for (int32 e = 0; e < 4; ++e) { if (Links & (1 << e)) { E[N++] = e; } }
			if (DeadEnds & Links)
			{
				for (int32 i = 0; i < N; ++i)
				{
					const bool bDead = (DeadEnds >> E[i]) & 1;
					S.A[S.NumSeg] = C;
					S.B[S.NumSeg] = bDead ? C + (EdgeMid[E[i]] - C) * (DeadEndAt / 0.5) : EdgeMid[E[i]];
					++S.NumSeg;
				}
				return S;
			}
			if (N == 2 && E[1] == Opposite(E[0]))
			{
				const int32 From = (Out == E[0]) ? E[1] : E[0], To = Opposite(From);
				S.NumSeg = 1; S.A[0] = EdgeMid[From]; S.B[0] = EdgeMid[To];
				return S;
			}
			if (N == 2)
			{
				// a bend: the quarter circle of radius 1/2 round the corner the two edges share
				S.bArc = true;
				const FVector2D M0 = EdgeMid[E[0]], M1 = EdgeMid[E[1]];
				S.ArcC = FVector2D((E[0] <= 1 ? M0.X : M1.X), (E[0] >= 2 ? M0.Y : M1.Y));
				const int32 From = (Out == E[0]) ? E[1] : E[0];
				const FVector2D R = EdgeMid[From] - S.ArcC, T(-R.Y, R.X);
				S.ArcSign = FVector2D::DotProduct(T, C - EdgeMid[From]) >= 0.0 ? 1.0 : -1.0;
				return S;
			}
			for (int32 i = 0; i < N; ++i)
			{
				// arms: into the middle, or out of it along the flow
				if (E[i] == Out) { S.A[S.NumSeg] = C; S.B[S.NumSeg] = EdgeMid[E[i]]; }
				else { S.A[S.NumSeg] = EdgeMid[E[i]]; S.B[S.NumSeg] = C; }
				++S.NumSeg;
			}
			if (N == 1 && Out == 0xFF) { S.A[0] = EdgeMid[E[0]]; S.B[0] = C; }
			return S;
		}
	};

	/** A point of the tile's grid with what the strip needs. */
	struct FSv
	{
		FVector P;              // Unreal units
		FVector N;
		double D = 0.0;         // distance to the centre line, tiles
		FVector2D Flow;         // map axes
		double Depth = 0.0;     // rivers: how far the bank is below the land here (Unreal units)
		double Bed = 0.0;       // day water: the bed's height under a water vertex (Unreal units)
		static FSv Lerp(const FSv& A, const FSv& B, double T)
		{
			FSv O;
			O.P = FMath::Lerp(A.P, B.P, T); O.N = FMath::Lerp(A.N, B.N, T).GetSafeNormal(); O.D = FMath::Lerp(A.D, B.D, T);
			O.Flow = FMath::Lerp(A.Flow, B.Flow, T); O.Depth = FMath::Lerp(A.Depth, B.Depth, T); O.Bed = FMath::Lerp(A.Bed, B.Bed, T);
			return O;
		}
	};

	/** Keeps the part of a convex polygon where Sign * (D - Cut) <= 0. */
	void ClipD(TArray<FSv>& Poly, double Cut, double Sign)
	{
		if (Poly.Num() == 0) { return; }
		TArray<FSv> Out;
		for (int32 i = 0; i < Poly.Num(); ++i)
		{
			const FSv& A = Poly[i];
			const FSv& B = Poly[(i + 1) % Poly.Num()];
			const double Fa = Sign * (A.D - Cut), Fb = Sign * (B.D - Cut);
			if (Fa <= 0.0) { Out.Add(A); }
			if ((Fa < 0.0 && Fb > 0.0) || (Fa > 0.0 && Fb < 0.0)) { Out.Add(FSv::Lerp(A, B, Fa / (Fa - Fb))); }
		}
		Poly = MoveTemp(Out);
	}

	/** One procedural mesh section's arrays. */
	struct FSec
	{
		TArray<FVector> P, N;
		TArray<FVector2D> Uv0, Uv1;
		TArray<FColor> C;
		TArray<int32> I;
		/** A triangle facing up (Unreal's front face: (b - a) x (c - a) points down for an up-facing surface). */
		void Tri(int32 A, int32 B, int32 Cc)
		{
			if (FVector::CrossProduct(P[B] - P[A], P[Cc] - P[A]).Z > 0.0) { I.Append({ A, Cc, B }); }
			else { I.Append({ A, B, Cc }); }
		}
		int32 Add(const FVector& Pos, const FVector& Nrm, const FVector2D& U0, const FVector2D& U1, const FColor& Col)
		{
			P.Add(Pos); N.Add(Nrm); Uv0.Add(U0); Uv1.Add(U1); C.Add(Col);
			return P.Num() - 1;
		}
	};

	// ---------------------------------------------------------------------------------------------------- stand-ins

	TMap<FName, TStrongObjectPtr<UStaticMesh>> GMine;

	const FColor Brick(150, 86, 64), Render(214, 202, 176), Plaster(226, 216, 194), Ochre(204, 170, 112), TileRoof(150, 72, 54), Slate(78, 82, 92),
		Thatch(170, 142, 92), Garden(78, 110, 52), Hedge(52, 82, 40), Paving(168, 160, 146), Stone(150, 146, 138), Wood(120, 92, 66), White(236, 234, 228), Red(170, 40, 34);

	/** A gabled house (Blender axes, metres, front towards +X): Depth along X, Width along Y, walls to Hw, the ridge
	 *  Hr above them along Y; its front FrontX. */
	void House(FWbKit& K, float FrontX, float Depth, float Width, float Hw, float Hr, const FColor& Wall, const FColor& Roof, float Y0 = 0.0f)
	{
		const float X1 = FrontX, X0 = FrontX - Depth, Xc = (X0 + X1) * 0.5f, Ov = 0.4f;
		K.Box(FVector3f(Xc, Y0, Hw * 0.5f), FVector3f(Depth, Width, Hw), Wall);
		const float W2 = Width * 0.5f + 0.2f, A = X1 + Ov, B = X0 - Ov, Z = Hw - 0.1f, R = Hw + Hr;
		K.Quad(FVector3f(A, Y0 - W2, Z), FVector3f(A, Y0 + W2, Z), FVector3f(Xc, Y0 + W2, R), FVector3f(Xc, Y0 - W2, R), Roof);
		K.Quad(FVector3f(B, Y0 + W2, Z), FVector3f(B, Y0 - W2, Z), FVector3f(Xc, Y0 - W2, R), FVector3f(Xc, Y0 + W2, R), Roof);
		K.Tri(FVector3f(X1, Y0 + Width * 0.5f, Hw), FVector3f(X0, Y0 + Width * 0.5f, Hw), FVector3f(Xc, Y0 + Width * 0.5f, R - 0.3f), Wall);
		K.Tri(FVector3f(X0, Y0 - Width * 0.5f, Hw), FVector3f(X1, Y0 - Width * 0.5f, Hw), FVector3f(Xc, Y0 - Width * 0.5f, R - 0.3f), Wall);
		// a door and windows on the front, a chimney
		K.Box(FVector3f(X1 + 0.03f, Y0, 1.1f), FVector3f(0.08f, 1.1f, 2.2f), FColor(70, 52, 40));
		for (float Yw : { -Width * 0.3f, Width * 0.3f }) { K.Box(FVector3f(X1 + 0.03f, Y0 + Yw, Hw * 0.55f), FVector3f(0.08f, 1.0f, 1.2f), FColor(52, 58, 66)); }
		K.Box(FVector3f(Xc - Depth * 0.15f, Y0 + Width * 0.3f, R - 0.2f), FVector3f(0.7f, 0.7f, 1.8f), Brick);
	}
}

UStaticMesh* AWbWorld::PartMesh(UWbGame* Game, FName Name)
{
	FWbAssets& A = Game->Assets();
	if (A.HasArt(Name)) { return A.Mesh(Name); }
	if (const TStrongObjectPtr<UStaticMesh>* Found = GMine.Find(Name)) { return Found->Get(); }
	const FString N = Name.ToString().ToLower();
	// street furniture without art: not drawn (as the station's furniture)
	if (N.StartsWith(TEXT("rd_")) && N != TEXT("rd_crossing")) { return nullptr; }
	A.Mesh(Name);     // counts it as a stand-in (standins.txt)
	FWbKit K;
	const uint32 Hv = GetTypeHash(N);
	auto Lawn = [&](float Front) { K.Box(FVector3f(0, 0, 0.04f), FVector3f(15.0f, 15.0f, 0.08f), Garden); K.Box(FVector3f(Front, 0, 0.5f), FVector3f(0.5f, 15.0f, 1.0f), Hedge); };
	if (N.StartsWith(TEXT("tw_cottage")))
	{
		Lawn(7.4f);
		const FColor Wl = N.EndsWith(TEXT("_a")) ? Render : N.EndsWith(TEXT("_b")) ? Brick : Ochre;
		House(K, 5.5f, 6.0f, 8.0f, 3.2f, 3.4f, Wl, N.EndsWith(TEXT("_c")) ? Thatch : TileRoof);
	}
	else if (N.StartsWith(TEXT("tw_terrace")))
	{
		const FColor Wl = N.EndsWith(TEXT("_a")) ? Brick : N.EndsWith(TEXT("_b")) ? Plaster : FColor(176, 110, 84);
		House(K, 5.5f, 9.0f, 15.6f, N.EndsWith(TEXT("_c")) ? 9.0f : 6.6f, 3.2f, Wl, N.EndsWith(TEXT("_b")) ? TileRoof : Slate);
		K.Box(FVector3f(-6.0f, 0, 0.04f), FVector3f(4.0f, 15.0f, 0.08f), Garden);
	}
	else if (N.StartsWith(TEXT("tw_shop")))
	{
		House(K, 5.5f, 9.0f, 11.0f, 6.8f, 3.2f, N.EndsWith(TEXT("_a")) ? Render : Brick, Slate);
		K.Box(FVector3f(6.3f, 0, 2.9f), FVector3f(1.6f, 9.0f, 0.15f), N.EndsWith(TEXT("_a")) ? FColor(46, 96, 70) : FColor(150, 52, 44));
	}
	else if (N.StartsWith(TEXT("tw_inn")))
	{
		House(K, 5.5f, 10.0f, 13.0f, 7.0f, 3.8f, Plaster, TileRoof);
		K.Box(FVector3f(-6.5f, 0, 0.04f), FVector3f(3.0f, 15.0f, 0.08f), Paving);
		K.Box(FVector3f(6.4f, 5.0f, 3.2f), FVector3f(0.1f, 1.2f, 0.9f), FColor(90, 60, 40));
	}
	else if (N.StartsWith(TEXT("tw_farm")))
	{
		Lawn(7.4f);
		House(K, 5.5f, 7.0f, 9.0f, 5.0f, 3.6f, N.EndsWith(TEXT("_a")) ? Render : Brick, TileRoof, 2.5f);
		House(K, -2.0f, 6.0f, 10.0f, 4.2f, 3.0f, Wood, Slate, -2.5f);
	}
	else if (N.StartsWith(TEXT("tw_church")))
	{
		K.Box(FVector3f(0, 0, 0.04f), FVector3f(15.0f, 15.0f, 0.08f), Garden);
		House(K, 1.5f, 12.0f, 7.0f, 7.0f, 4.5f, Stone, Slate);
		K.Box(FVector3f(3.5f, 0, 8.5f), FVector3f(4.0f, 4.0f, 17.0f), Stone);
		K.Cone(FVector3f(3.5f, 0, 17.0f), 2.6f, 6.0f, 4, Slate);
	}
	else if (N.StartsWith(TEXT("tw_townhall")))
	{
		K.Box(FVector3f(0, 0, 0.04f), FVector3f(15.0f, 15.0f, 0.08f), Paving);
		House(K, 5.0f, 10.0f, 13.0f, 9.0f, 3.5f, Ochre, Slate);
		K.Box(FVector3f(0, 0, 13.5f), FVector3f(2.2f, 2.2f, 3.0f), White);
		K.Cone(FVector3f(0, 0, 15.0f), 1.6f, 2.5f, 4, Slate);
	}
	else if (N.StartsWith(TEXT("tw_square")))
	{
		K.Box(FVector3f(0, 0, 0.06f), FVector3f(15.6f, 15.6f, 0.12f), Paving);
		K.Prism(FVector3f(0, 0, 0), 1.8f, 0.6f, 10, Stone);
		K.Prism(FVector3f(0, 0, 0.6f), 0.3f, 2.2f, 6, Stone);
		for (const FVector3f& T : { FVector3f(5.5f, 5.5f, 0), FVector3f(-5.5f, 5.5f, 0), FVector3f(5.5f, -5.5f, 0), FVector3f(-5.5f, -5.5f, 0) })
		{
			K.Prism(T, 0.12f, 2.0f, 5, Wood);
			K.Blob(T + FVector3f(0, 0, 3.0f), FVector3f(1.5f, 1.5f, 1.4f), FColor(70, 104, 56));
		}
	}
	else if (N.StartsWith(TEXT("sc_rock")))
	{
		// boulders and stones within a 12 m circle
		const int32 Count = 3 + Hv % 3;
		for (int32 i = 0; i < Count; ++i)
		{
			const uint32 R = Hash(int32(Hv & 0xFFFF), i, 7u);
			const float Ang = float(Rand01(R)) * 2.0f * PI, Dist = i == 0 ? 0.0f : 1.5f + 3.0f * float(Rand01(R >> 3));
			const float S = (i == 0 ? 2.4f : 0.8f + 1.2f * float(Rand01(R >> 7)));
			const uint8 G = uint8(128 + (R >> 11) % 40);
			K.Blob(FVector3f(FMath::Cos(Ang) * Dist, FMath::Sin(Ang) * Dist, S * 0.25f), FVector3f(S * 1.1f, S * 0.9f, S * 0.75f), FColor(G, G - 4, G - 12));
		}
	}
	else if (N == TEXT("rd_crossing"))
	{
		// planks over the rails (rail along X) across 6 m of road; white posts with a red and white bar at the road's edges
		K.Box(FVector3f(0, 0, 0.47f), FVector3f(6.0f, 3.6f, 0.12f), Wood);
		for (float Sx : { -1.0f, 1.0f })
		{
			for (float Sy : { -1.0f, 1.0f })
			{
				K.Box(FVector3f(Sx * 3.4f, Sy * 3.2f, 0.7f), FVector3f(0.2f, 0.2f, 1.4f), White);
			}
			K.Box(FVector3f(Sx * 3.4f, 0, 1.25f), FVector3f(0.12f, 6.2f, 0.12f), Red);
		}
	}
	else { return A.Mesh(Name); }
	UStaticMesh* M = K.Build(GetTransientPackage(), A.LitMaterial());
	// named as the art would be, so the preview finds rocks by name (AWbRail::HideTrees)
	M->Rename(*MakeUniqueObjectName(GetTransientPackage(), UStaticMesh::StaticClass(), FName(*(TEXT("SMW_") + N))).ToString(), nullptr, REN_DontCreateRedirectors | REN_NonTransactional);
	GMine.Add(Name, TStrongObjectPtr<UStaticMesh>(M));
	return M;
}

FName AWbWorld::HouseMesh(wbg::HouseKind Kind, uint32 Variant)
{
	static const TCHAR* const Abc[3] = { TEXT("a"), TEXT("b"), TEXT("c") };
	switch (Kind)
	{
	case wbg::HouseKind::Cottage:
	{
		// town-look (day 2026-11-22): five cottages (a timber-framed one and a detached villa added) where the art has them
		static const TCHAR* const Cottages[5] = { TEXT("tw_cottage_a"), TEXT("tw_cottage_b"), TEXT("tw_cottage_c"), TEXT("tw_cottage_d"), TEXT("tw_villa") };
		const bool bFive = FWbTune::Get().F(TEXT("town.more_houses"), 1.0f) >= 0.5f;
		return FName(Cottages[bFive ? Variant % 5 : Variant % 3]);
	}
	case wbg::HouseKind::Terrace: return FName(*FString::Printf(TEXT("tw_terrace_%s"), Abc[Variant % 3]));
	case wbg::HouseKind::Shop: return FName(*FString::Printf(TEXT("tw_shop_%s"), Abc[Variant % 2]));
	case wbg::HouseKind::Inn: return FName(TEXT("tw_inn"));
	case wbg::HouseKind::Farm: return FName(*FString::Printf(TEXT("tw_farm_%s"), Abc[Variant % 2]));
	case wbg::HouseKind::Church: return FName(TEXT("tw_church"));
	case wbg::HouseKind::TownHall: return FName(TEXT("tw_townhall"));
	default: return FName(TEXT("tw_square"));
	}
}

FName AWbWorld::HouseMeshAged(wbg::HouseKind Kind, uint32 Variant, int32 Age, bool bFlats) const
{
	if (Age >= 3 && Game)
	{
		// step 4a (the notes of step 4a-third-age section 9): the houses of about 1950: semi-detached pairs, rendered rows
		// (a block of flats in a town of 50 houses with Modern towns), flat-roofed shops; the rest keep the second age's
		static const TCHAR* const Ab[2] = { TEXT("a"), TEXT("b") };
		FName N;
		switch (Kind)
		{
		case wbg::HouseKind::Cottage: N = FName(*FString::Printf(TEXT("house_semi3_%s"), Ab[Variant % 2])); break;
		case wbg::HouseKind::Terrace: N = bFlats ? FName(*FString::Printf(TEXT("house_flats3_%s"), Ab[Variant % 2])) : FName(TEXT("house_row3_a")); break;
		case wbg::HouseKind::Shop: N = TEXT("house_shop3_a"); break;
		default: break;
		}
		if (!N.IsNone())
		{
			if (Game->Assets().HasArt(N)) { return N; }
			const FString Ns = N.ToString();
			if (Ns.EndsWith(TEXT("_b"))) { const FString Sa = Ns.LeftChop(1) + TEXT("a"); if (Game->Assets().HasArt(FName(*Sa))) { return FName(*Sa); } }
			if (bFlats && Game->Assets().HasArt(TEXT("house_row3_a"))) { return TEXT("house_row3_a"); }
		}
		// not made yet: the second age's look (never a stand-in)
	}
	if (Age >= 2 && Game)
	{
		// step 3: the second age's houses (art-age2: the notes of step 3-second-age section 13), a and b where the art has both
		static const TCHAR* const Ab[2] = { TEXT("a"), TEXT("b") };
		FName N;
		switch (Kind)
		{
		case wbg::HouseKind::Cottage: N = FName(*FString::Printf(TEXT("house_villa2_%s"), Ab[Variant % 2])); break;
		case wbg::HouseKind::Terrace: N = FName(*FString::Printf(TEXT("house_terrace2_%s"), Ab[Variant % 2])); break;
		case wbg::HouseKind::Shop: N = FName(*FString::Printf(TEXT("house_shop2_%s"), Ab[Variant % 2])); break;
		case wbg::HouseKind::Inn: N = TEXT("house_hotel"); break;     // the inn's place in the second age (s3-art-c)
		case wbg::HouseKind::TownHall: N = TEXT("house_townhall2"); break;     // the decision: the stone town hall (s3-art-e)
		default: break;
		}
		if (!N.IsNone())
		{
			if (Game->Assets().HasArt(N)) { return N; }
			const FString Ns = N.ToString();
			if (Ns.EndsWith(TEXT("_b"))) { const FString Sa = Ns.LeftChop(1) + TEXT("a"); if (Game->Assets().HasArt(FName(*Sa))) { return FName(*Sa); } }     // only the a variant made
		}
	}
	return HouseMesh(Kind, Variant);
}

// -------------------------------------------------------------------------------------------------------- the town's fabric

namespace
{
	/** A tile a plot may lie on: free of everything built or laid out, not rocks, not a field, flat. */
	bool PlotFree(const wbg::Core& C, int32 X, int32 Y)
	{
		if (X < 1 || Y < 1 || X >= int32(C.width()) - 1 || Y >= int32(C.height()) - 1) { return false; }
		const wbg::Tile T = C.tile(X, Y);
		if (T.pieces || T.water || T.shore || T.bridge_head || T.tunnel_mouth || T.foundation || T.under_bridge || T.structure || T.station || T.depot
			|| T.river_bank || T.taken() || T.rocks || T.field) { return false; }
		const int32 H0 = C.point(X, Y);
		return H0 > 0 && C.point(X + 1, Y) == H0 && C.point(X, Y + 1) == H0 && C.point(X + 1, Y + 1) == H0;
	}
	int32 Cheb(int32 Ax, int32 Ay, int32 Bx, int32 By) { return FMath::Max(FMath::Abs(Ax - Bx), FMath::Abs(Ay - By)); }
	/** The edge (0 W, 1 E, 2 S, 3 N) towards a road of this town, or -1. */
	int32 RoadEdge(const wbg::Core& C, int32 X, int32 Y, uint32 Town, uint32 H)
	{
		for (int32 k = 0; k < 4; ++k)
		{
			const int32 e = int32((k + H) & 3);
			const wbg::Tile N = C.tile(X + EdgeStep[e].X, Y + EdgeStep[e].Y);
			if (N.road && (Town == 0 || N.town == Town)) { return e; }
		}
		return -1;
	}
}

uint8 AWbWorld::PlotKind(const wbg::Core& C, int32 X, int32 Y, double* OutYawDeg)
{
	if (!PlotFree(C, X, Y)) { return 0; }
	// the town it belongs to: the nearest house within two tiles (plots stay among houses: none along a lane beyond them)
	uint32 TownId = 0;
	int32 Nh4 = 0, Nh8 = 0, Nr4 = 0, HouseEdge = -1, Near = 99;
	for (int32 dy = -2; dy <= 2; ++dy)
	{
		for (int32 dx = -2; dx <= 2; ++dx)
		{
			if (!dx && !dy) { continue; }
			const int32 Nx = X + dx, Ny = Y + dy;
			if (Nx < 0 || Ny < 0 || Nx >= int32(C.width()) || Ny >= int32(C.height())) { continue; }
			const wbg::Tile N = C.tile(Nx, Ny);
			const int32 D = FMath::Max(FMath::Abs(dx), FMath::Abs(dy));
			const bool bEdge = D == 1 && (dx == 0 || dy == 0);
			if (N.house)
			{
				if (D < Near) { Near = D; TownId = N.town; }
				if (D == 1) { ++Nh8; }
				if (bEdge) { ++Nh4; if (HouseEdge < 0) { HouseEdge = dx < 0 ? 0 : dx > 0 ? 1 : dy < 0 ? 2 : 3; } }
			}
			if (N.road && bEdge && N.town) { ++Nr4; }
		}
	}
	if (!TownId) { return 0; }
	const std::vector<wbg::Town> Towns = C.towns();
	const wbg::Town* Tw = nullptr;
	for (const wbg::Town& T : Towns) { if (T.id == TownId) { Tw = &T; break; } }
	if (!Tw) { return 0; }
	static const int32 Reach[3] = { 3, 5, 8 };
	const int32 Rch = Reach[FMath::Clamp<int32>(Tw->size, 0, 2)];
	const uint32 Hp = Hash(X, Y, 911u);
	// the green: the free tile on one of the town's streets nearest its centre, within the town's reach (its hash
	// breaks ties); a town with no such tile has none
	uint8 Kind = 0;
	int32 Face = -1;
	if (Nr4 > 0 && Cheb(X, Y, Tw->cx, Tw->cy) <= Rch)
	{
		int64 Best = TNumericLimits<int64>::Max();
		FIntPoint At(-1, -1);
		for (int32 Ty = Tw->cy - Rch; Ty <= Tw->cy + Rch; ++Ty)
		{
			for (int32 Tx = Tw->cx - Rch; Tx <= Tw->cx + Rch; ++Tx)
			{
				if (!PlotFree(C, Tx, Ty) || RoadEdge(C, Tx, Ty, TownId, 0) < 0) { continue; }
				const int64 Score = int64(Cheb(Tx, Ty, Tw->cx, Tw->cy)) * 4096 + (Hash(Tx, Ty, 913u) & 4095);
				if (Score < Best) { Best = Score; At = FIntPoint(Tx, Ty); }
			}
		}
		if (At == FIntPoint(X, Y)) { Kind = 6; Face = RoadEdge(C, X, Y, TownId, Hp); }
	}
	if (!Kind)
	{
		const bool bNear = Cheb(X, Y, Tw->cx, Tw->cy) <= Rch * 2 / 5 + 1;
		const uint32 R = (Hp >> 8) % 100;
		// a yard only in a town's middle, now and then, never two side by side (a chequer of tiles)
		const bool bYard = bNear && Tw->size == 2 && R < 18 && ((X ^ Y) & 1) == 0;
		if (Nh4 > 0)
		{
			Kind = uint8(bYard ? 5 : R < 45 ? 1 : R < 70 ? 2 : R < 85 ? 3 : 4);
			Face = HouseEdge;
		}
		else if (Nr4 > 0)
		{
			Kind = uint8(bYard ? 5 : R < 35 ? 4 : R < 65 ? 2 : R < 85 ? 7 : 3);
			Face = RoadEdge(C, X, Y, TownId, Hp);
		}
		else { Kind = uint8(R < 30 ? 3 : R < 60 ? 4 : R < 85 ? 7 : 2); Face = int32(Hp & 3); }
	}
	if (OutYawDeg) { *OutYawDeg = EdgeYaw(Face < 0 ? int32(Hp & 3) : Face); }
	return Kind;
}

bool AWbWorld::IsPlot(const UWbGame* Game, int32 X, int32 Y)
{
	if (!Game || FWbTune::Get().F(TEXT("town.plots"), 1.0f) < 0.5f) { return false; }
	return PlotKind(Game->Core(), X, Y) != 0;
}

// -------------------------------------------------------------------------------------------------------- the actor

AWbWorld::AWbWorld()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AWbWorld::Init(UWbGame* InGame)
{
	Game = InGame;
	// night-fields: the farm fields are their own actor, built and rebuilt with the world
	if (!Fields && GetWorld())
	{
		FActorSpawnParameters Sp;
		Fields = GetWorld()->SpawnActor<AWbFields>(Sp);
		if (Fields) { Fields->Init(InGame); }
	}
	FWbAssets& A = Game->Assets();
	RoadMat = A.ArtMaterial(TEXT("Road"));
	RoadTownMat = A.ArtMaterial(TEXT("RoadTown"));
	if (!RoadTownMat) { RoadTownMat = RoadMat; }
	// The roads' colours: the art's (M_TileRoad), unless tune.txt names road.gravel_tint, road.setts_tint,
	// road.flags_tint or road.kerb_tint (then a dynamic instance over the art's carries them).
	{
		const FWbTune& Tune = FWbTune::Get();
		const FLinearColor None(-1.0f, -1.0f, -1.0f, -1.0f);
		const TPair<const TCHAR*, const TCHAR*> Keys[4] = { { TEXT("road.gravel_tint"), TEXT("Tint") }, { TEXT("road.setts_tint"), TEXT("SettsTint") },
			{ TEXT("road.flags_tint"), TEXT("FlagsTint") }, { TEXT("road.kerb_tint"), TEXT("KerbTint") } };
		bool bAny = false;
		for (const auto& K : Keys) { bAny |= Tune.C(K.Key, None).R >= 0.0f; }
		auto Over = [&](UMaterialInterface* Base) -> UMaterialInterface*
		{
			if (!Base || !bAny) { return Base; }
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
			for (const auto& K : Keys) { const FLinearColor C = Tune.C(K.Key, None); if (C.R >= 0.0f) { M->SetVectorParameterValue(K.Value, C); } }
			return M;
		};
		const bool bSame = RoadTownMat == RoadMat;
		RoadMat = Over(RoadMat);
		RoadTownMat = bSame ? RoadMat.Get() : Over(RoadTownMat);
	}
	PlainMat = A.LitMaterial();
	{
		UMaterialInstanceDynamic* Foam = UMaterialInstanceDynamic::Create(A.GhostMaterial(), this);
		Foam->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("river.foam_color"), FLinearColor(0.80f, 0.84f, 0.82f)));
		Foam->SetScalarParameterValue(TEXT("Opacity"), FWbTune::Get().F(TEXT("river.foam_opacity"), 0.42f));
		FoamMat = Foam;
	}
	// look-c: the rivers are the lakes' water (with its water.mat.* tune overrides: the same mirror and ripples)
	WaterMat = Game->GetLand() ? Game->GetLand()->TunedWater() : nullptr;
	if (!WaterMat) { WaterMat = A.ArtMaterial(kRiverWater); }
	if (!WaterMat) { WaterMat = A.ArtMaterial(TEXT("TileWater")); }
	if (!WaterMat) { WaterMat = A.WaterMaterial(); }
	GroundMat = Game->GetLand() ? Game->GetLand()->GroundMaterial() : nullptr;
	if (!GroundMat) { GroundMat = A.LandMaterial(); }
	UE_LOG(LogWb, Display, TEXT("LogWb: world drawn with road %s, town road %s, river water %s"), RoadMat ? *RoadMat->GetName() : TEXT("(stand-in)"),
		RoadTownMat ? *RoadTownMat->GetName() : TEXT("(stand-in)"), WaterMat ? *WaterMat->GetName() : TEXT("(none)"));
}

void AWbWorld::RebuildAll()
{
	PendingWorld.Reset(); PendingFields.Reset();     // fix-2a: all of it is drawn now
	Rising.Reset(); SitesDrawn.Reset(); bGrowPrimed = false;     // 2b: a new map or a loaded game: nothing settles
	TurnHouses.Reset(); bTurnHeld = false; TurnReleasedAt = -1.0;     // step 3 (a turn that is under way keeps its serial: it is not begun again)
	W = Game->Core().width();
	H = Game->Core().height();
	ChunksX = (W + Chunk - 1) / Chunk;
	ChunksY = (H + Chunk - 1) / Chunk;
	for (UProceduralMeshComponent* C : Chunks) { if (C) { C->ClearAllMeshSections(); } }
	Chunks.SetNum(ChunksX * ChunksY);
	for (auto& Set : ChunkSets) { for (auto& KV : Set) { if (KV.Value) { KV.Value->ClearInstances(); } } }
	ChunkSets.SetNum(ChunksX * ChunksY);
	const double T0 = FPlatformTime::Seconds();
	for (int32 Cy = 0; Cy < ChunksY; ++Cy) { for (int32 Cx = 0; Cx < ChunksX; ++Cx) { BuildChunk(Cx, Cy); } }
	ReadLabels();
	UE_LOG(LogWb, Display, TEXT("LogWb: world drawn in %.1f ms: %d towns"), (FPlatformTime::Seconds() - T0) * 1000.0, Labels.Num());
	if (Fields) { Fields->RebuildAll(); }     // night-fields
}

void AWbWorld::Rebuild(const TArray<FIntPoint>& Tiles)
{
	TSet<int32> Set;
	for (const FIntPoint& T : Tiles)
	{
		if (T.X < 0 || T.Y < 0 || T.X >= W || T.Y >= H) { continue; }
		Set.Add((T.Y / Chunk) * ChunksX + T.X / Chunk);
		// town-look: a tile in or beside a town changes which tiles carry plots (and where its green is): its chunks
		for (const FWbTownLabel& L : Labels)
		{
			if (T.X < L.Lo.X - 2 || T.Y < L.Lo.Y - 2 || T.X > L.Hi.X + 2 || T.Y > L.Hi.Y + 2) { continue; }
			for (int32 Cy = FMath::Max(0, (L.Lo.Y - 2) / Chunk); Cy <= FMath::Min(ChunksY - 1, (L.Hi.Y + 2) / Chunk); ++Cy)
			{
				for (int32 Cx = FMath::Max(0, (L.Lo.X - 2) / Chunk); Cx <= FMath::Min(ChunksX - 1, (L.Hi.X + 2) / Chunk); ++Cx) { Set.Add(Cy * ChunksX + Cx); }
			}
		}
	}
	// fix-2a: queued, drawn over the next frames (DrainRebuilds); world.rebuild_deferred 0 draws them at once, as before
	if (FWbTune::Get().F(TEXT("world.rebuild_deferred"), 1.0f) < 0.5f)
	{
		for (int32 C : Set) { BuildChunk(C % ChunksX, C / ChunksX); }
		if (Fields) { Fields->Rebuild(Tiles); }     // night-fields
		return;
	}
	for (int32 C : Set) { PendingWorld.AddUnique(C); }
	if (Fields)
	{
		TSet<int32> F;
		Fields->ChunksOf(Tiles, F);
		for (int32 C : F) { PendingFields.AddUnique(C); }
	}
	QueuedFrame = GFrameCounter;
}

bool AWbWorld::HouseInstance(int32 X, int32 Y, FName& OutKey, FTransform& OutXf, int32 AgeOverride) const
{
	const wbg::Core& Core = Game->Core();
	if (X < 0 || Y < 0 || X >= W || Y >= H || !Core.tile(X, Y).house) { return false; }
	const wbg::House Hs = Core.house(X, Y);
	if (Hs.site) { return false; }
	// the model by kind, variant and (step 3) the age it was built in; its colours by the variant's other bits (four
	// livery sets a model)
	// step 3: a town re-dressed at the turn has the second age's town hall (the core keeps the hall's own age at 1)
	int32 Age = AgeOverride > 0 ? AgeOverride : int32(Hs.age);
	if (AgeOverride <= 0 && Age < 2 && Hs.kind == wbg::HouseKind::TownHall && TownIsAge2(Hs.town)) { Age = 2; }
	const FName Mn = HouseMeshAged(Hs.kind, Hs.variant, Age, Age >= 3 && Hs.kind == wbg::HouseKind::Terrace && IsFlats(Hs));
	const int32 Sets = FMath::Clamp(int32(FWbTune::Get().F(TEXT("town.livery_sets"), 4.0f)), 1, 8);
	OutKey = Game->Assets().HasArt(Mn) ? FName(*FString::Printf(TEXT("%s#%d"), *Mn.ToString(), int32((Hs.variant >> 2) % uint32(Sets)))) : Mn;
	// mirrored across its own X axis by one more bit (the art's note: no lettering, ends joinable)
	const double Mirror = ((Hs.variant >> 5) & 1) ? -1.0 : 1.0;
	OutXf = FTransform(FRotator(0, Wb::YawFromMapDeg(Hs.yaw_deg), 0), Wb::ToUE(X + 0.5, Y + 0.5, Hs.z), FVector(1.0, Mirror, 1.0));
	return true;
}

void AWbWorld::TickGrow()
{
	if (!Game || W <= 0) { return; }
	const wbg::Core& Core = Game->Core();
	const FWbChain& Ch = Game->Chain();
	const FWbTune& Tune = FWbTune::Get();
	const double Now = FPlatformTime::Seconds();
	const double RiseS = Tune.F(TEXT("town.site_rise_s"), 0.55f), GoneS = Tune.F(TEXT("town.site_gone_s"), 0.4f), SettleS = Tune.F(TEXT("town.house_settle_s"), 0.5f);
	// the labels follow the towns (a town that grows a tier, its bounds)
	if (Core.towns_revision() != LabelsRev) { LabelsRev = Core.towns_revision(); ReadLabels(); }
	auto QueueChunk = [this](const FIntPoint& T) { PendingWorld.AddUnique((T.Y / Chunk) * ChunksX + T.X / Chunk); QueuedFrame = GFrameCounter - 1; };
	auto Dust = [this](const FVector& At, int32 N, float Scale)
	{
		if (AWbChainDraw* Cd = Game->GetChainDraw()) { Cd->Puff(At + FVector(0, 0, 80.0), N, 0, Scale); }
	};
	// ---- the sites that stand: new ones rise in ----
	TSet<FIntPoint> Live;
	for (const FWbBuildSite& S : Ch.BuildSites())
	{
		Live.Add(S.Tile);
		if (SitesDrawn.Contains(S.Tile)) { continue; }
		FGrowSite G;
		G.Kind = S.Kind;
		G.Mesh = S.Kind == 2 ? NAME_None : S.Size ? FName(TEXT("tw_site_l")) : FName(TEXT("tw_site_s"));
		G.Xf = FTransform(FRotator(0, Wb::YawFromMapDeg(S.YawDeg), 0), Wb::ToUE(S.Tile.X + 0.5, S.Tile.Y + 0.5, Game->GetLand() ? Game->GetLand()->SurfaceLevel(S.Tile.X + 0.5, S.Tile.Y + 0.5) : double(Core.point(S.Tile.X, S.Tile.Y))));
		G.T0 = bGrowPrimed ? Now : -1e9;     // a loaded game's sites stand as they were
		if (bGrowPrimed) { Dust(G.Xf.GetLocation(), 8, 1.4f); AWbBuildFx::Sound(EWbFxSound::PieceLand, G.Xf.GetLocation()); }
		SitesDrawn.Add(S.Tile, G);
	}
	// ---- the sites that are done: the site shrinks away, its house (or its piece of street) comes ----
	for (auto& KV : SitesDrawn)
	{
		FGrowSite& G = KV.Value;
		if (Live.Contains(KV.Key) || G.GoneAt >= 0.0) { continue; }
		G.GoneAt = Now;
		FGrowHouse Hh;
		if (G.Kind != 2 && HouseInstance(KV.Key.X, KV.Key.Y, Hh.Key, Hh.Xf))
		{
			Hh.T0 = Now;
			Rising.Add(KV.Key, Hh);
			++HousesSettled;
			AWbBuildFx::Sound(EWbFxSound::DepotLand, Hh.Xf.GetLocation());
		}
		Dust(G.Xf.GetLocation(), G.Kind == 2 ? 6 : 12, 1.6f);
	}
	bGrowPrimed = true;
	// ---- drawn ----
	TMap<FName, TArray<FTransform>> B;
	for (auto It = SitesDrawn.CreateIterator(); It; ++It)
	{
		FGrowSite& G = It.Value();
		if (G.GoneAt >= 0.0 && Now - G.GoneAt > GoneS) { It.RemoveCurrent(); continue; }
		if (G.Mesh.IsNone()) { continue; }
		FTransform X = G.Xf;
		// rises out of the ground with a small overshoot; goes by sinking as the house lands
		const double Up = FMath::Clamp((Now - G.T0) / RiseS, 0.0, 1.0);
		double Sz = 1.0 - FMath::Pow(1.0 - Up, 3.0) + 0.08 * FMath::Sin(Up * PI) * (Up < 1.0 ? 1.0 : 0.0);
		if (G.GoneAt >= 0.0) { Sz *= 1.0 - FMath::Clamp((Now - G.GoneAt) / GoneS, 0.0, 1.0); }
		X.SetScale3D(FVector(1.0, 1.0, FMath::Max(0.02, Sz)));
		B.FindOrAdd(G.Mesh).Add(X);
	}
	TickTurnHouses(B);     // step 3: the turn's wave
	for (auto It = Rising.CreateIterator(); It; ++It)
	{
		FGrowHouse& Hh = It.Value();
		const double t = FMath::Clamp((Now - Hh.T0) / SettleS, 0.0, 1.0);
		if (t >= 1.0 && !Hh.bDone) { Hh.bDone = true; Hh.DoneAt = Now; QueueChunk(It.Key()); }     // the chunk draws it from now on
		if (Hh.bDone && Now - Hh.DoneAt > 0.3) { It.RemoveCurrent(); continue; }
		// drops in and settles with a small overshoot, as everything built does
		FTransform X = Hh.Xf;
		const double Drop = (1.0 - t) * (1.0 - t) * 500.0;
		const double Squash = 1.0 + 0.07 * FMath::Sin(FMath::Clamp((t - 0.55) / 0.45, 0.0, 1.0) * PI);
		X.AddToTranslation(FVector(0, 0, Drop));
		const FVector Sc = X.GetScale3D();
		X.SetScale3D(FVector(Sc.X, Sc.Y, Sc.Z * (t < 1.0 ? FMath::Min(1.0, 0.25 + 0.75 * t / 0.55) / Squash : 1.0)));
		B.FindOrAdd(Hh.Key).Add(X);
	}
	// the grow layer's own components (movable; the chunks' are static)
	for (auto& KV : GrowSet) { if (KV.Value && !B.Contains(KV.Key) && KV.Value->GetInstanceCount()) { KV.Value->ClearInstances(); GrowLast.Remove(KV.Key); } }
	for (const auto& KV : B)
	{
		TObjectPtr<UInstancedStaticMeshComponent>& Comp = GrowSet.FindOrAdd(KV.Key);
		if (!Comp)
		{
			FString Base = KV.Key.ToString(), Livery;
			const bool bLivery = Base.Split(TEXT("#"), &Base, &Livery);
			UStaticMesh* M = Base.StartsWith(TEXT("tw_site_")) ? AWbChainDraw::PartMesh(Game, FName(*Base)) : PartMesh(Game, FName(*Base));
			if (!M) { continue; }
			Comp = NewObject<UInstancedStaticMeshComponent>(this);
			Comp->SetupAttachment(RootComponent);
			Comp->SetStaticMesh(M);
			if (bLivery) { ApplyLivery(Comp, M, FCString::Atoi(*Livery)); }
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetCastShadow(true);
			Comp->SetMobility(EComponentMobility::Movable);
			Comp->RegisterComponent();
			AllComponents.Add(Comp);
		}
		// step 4a (the turn's frame rate): only a component whose transforms changed since the last frame is touched (in
		// the turn's wave most houses wait or have landed; one ring or two moves at a time)
		TArray<FTransform>& Was = GrowLast.FindOrAdd(KV.Key);
		bool bSame = Comp->GetInstanceCount() == KV.Value.Num() && Was.Num() == KV.Value.Num();
		for (int32 i = 0; bSame && i < KV.Value.Num(); ++i) { bSame = Was[i].Equals(KV.Value[i], 0.01); }
		if (bSame) { continue; }
		Was = KV.Value;
		if (Comp->GetInstanceCount() == KV.Value.Num()) { Comp->BatchUpdateInstancesTransforms(0, KV.Value, true, true, true); }
		else { Comp->ClearInstances(); Comp->AddInstances(KV.Value, false, true, false); }
	}
}

bool AWbWorld::IsFlats(const wbg::House& Hs) const
{
	// step 4a (rule 26, s4a-core-d): the core decides which terraces of the third age are flats (at most one in five, in
	// a big town's outer ring, saved with the house); drawn exactly as it says
	return Hs.flats;
}

bool AWbWorld::TownIsAge2(uint32 Town) const
{
	// any house of the town in the second age's manner (the re-dress, or built since the turn); asked again when the
	// towns change
	const wbg::Core& Core = Game->Core();
	if (Core.towns_revision() != Age2TownsRev) { Age2TownsRev = Core.towns_revision(); Age2Towns.Reset(); }
	if (const bool* B = Age2Towns.Find(Town)) { return *B; }
	bool bAny = false;
	for (const FWbTownLabel& L : Labels)
	{
		if (L.Id != Town) { continue; }
		for (int32 Y = L.Lo.Y; Y <= L.Hi.Y && !bAny; ++Y)
		{
			for (int32 X = L.Lo.X; X <= L.Hi.X && !bAny; ++X)
			{
				if (X < 0 || Y < 0 || X >= W || Y >= H || !Core.tile(X, Y).house) { continue; }
				const wbg::House Hx = Core.house(X, Y);
				bAny = Hx.town == Town && Hx.age >= 2;
			}
		}
	}
	Age2Towns.Add(Town, bAny);
	return bAny;
}

void AWbWorld::TickTurnHouses(TMap<FName, TArray<FTransform>>& B)
{
	const FWbTurn& Tn = Game->Chain().Turn();
	const wbg::Core& Core = Game->Core();
	auto QueueChunk = [this](const FIntPoint& T) { PendingWorld.AddUnique((T.Y / Chunk) * ChunksX + T.X / Chunk); QueuedFrame = GFrameCounter - 1; };
	if (Tn.Serial != TurnSerial)
	{
		// a turn began: every re-dressed house is taken out of its chunk and drawn here, the old one until its moment
		TurnSerial = Tn.Serial;
		const double TurnT0 = FPlatformTime::Seconds();
		Age2Towns.Reset();     // (the town halls of the towns that re-dressed)
		for (const auto& KV : TurnHouses) { QueueChunk(KV.Key); }
		TurnHouses.Reset(); bTurnHeld = false; TurnReleasedAt = -1.0;
		if (Tn.bOn)
		{
			for (const auto& KV : Tn.Houses)
			{
				FTurnHouse Th;
				Th.At = KV.Value;
				FTransform Xn;
				if (!HouseInstance(KV.Key.X, KV.Key.Y, Th.OldKey, Th.Xf, 1) || !HouseInstance(KV.Key.X, KV.Key.Y, Th.NewKey, Xn, Tn.bReal ? 0 : Tn.Age + 1)) { continue; }
				TurnHouses.Add(KV.Key, Th);
				QueueChunk(KV.Key);
			}
			bTurnHeld = TurnHouses.Num() > 0;
			UE_LOG(LogWb, Display, TEXT("LogWb: turn: %d houses re-dress in a wave (%.1f ms)"), TurnHouses.Num(), (FPlatformTime::Seconds() - TurnT0) * 1000.0);
		}
	}
	if (TurnHouses.Num() == 0) { return; }
	const double Now = FPlatformTime::Seconds();
	if (!Tn.bOn && bTurnHeld)
	{
		// the turn is over: the chunks draw the houses again; this layer lets go once they have (a moment later)
		bTurnHeld = false;
		TurnReleasedAt = Now;
		for (const auto& KV : TurnHouses) { QueueChunk(KV.Key); }
	}
	if (!bTurnHeld && (PendingWorld.Num() == 0 && Now - TurnReleasedAt > 0.5)) { TurnHouses.Reset(); return; }
	const FWbTune& Tune = FWbTune::Get();
	const float SettleS = Tune.F(TEXT("town.house_settle_s"), 0.5f);
	// every house is in the lists for the whole wave, old and new and its scaffolding, the ones not to be seen shrunk
	// away under the ground: the instance counts never change while it plays, so only transforms move (a count that
	// changes rebuilds a component's render data: the turn's first measure had render-thread spikes of 38 ms)
	auto Hidden = [](const FTransform& X) { FTransform H = X; H.AddToTranslation(FVector(0, 0, -3000.0)); H.SetScale3D(FVector(0.001)); return H; };
	for (auto& KV : TurnHouses)
	{
		FTurnHouse& Th = KV.Value;
		if (!bTurnHeld || Tn.bSkipped) { B.FindOrAdd(Th.NewKey).Add(Th.Xf); continue; }     // the end state (a skip: at once)
		if (Tn.T < Th.At)
		{
			B.FindOrAdd(Th.OldKey).Add(Th.Xf);
			B.FindOrAdd(Th.NewKey).Add(Hidden(Th.Xf));
			B.FindOrAdd(TEXT("tw_site_s")).Add(Hidden(Th.Xf));
			continue;
		}
		B.FindOrAdd(Th.OldKey).Add(Hidden(Th.Xf));
		const float U = FMath::Clamp((Tn.T - Th.At) / SettleS, 0.0f, 1.0f);
		if (!Th.bPuffed)
		{
			// the moment it rebuilds: a puff of brick dust, the scaffolding flickers up and away
			Th.bPuffed = true;
			if (AWbChainDraw* Cd = Game->GetChainDraw()) { Cd->Puff(Th.Xf.GetLocation() + FVector(0, 0, 120.0), 7, 2, 1.5f); }
		}
		// the scaffolding: up in a tenth of a second, away by the time the house has landed
		const float Sc = U < 0.2f ? U / 0.2f : FMath::Max(0.0f, 1.0f - (U - 0.2f) / 0.5f);
		if (Sc > 0.02f)
		{
			FTransform Sx = Th.Xf;
			Sx.SetScale3D(FVector(1.0, 1.0, Sc));
			B.FindOrAdd(TEXT("tw_site_s")).Add(Sx);
		}
		else { B.FindOrAdd(TEXT("tw_site_s")).Add(Hidden(Th.Xf)); }
		// the new house drops in and settles with a small overshoot, as a town's new house does
		FTransform X = Th.Xf;
		const double Drop = (1.0 - U) * (1.0 - U) * 420.0;
		const double Squash = 1.0 + 0.07 * FMath::Sin(FMath::Clamp((U - 0.55) / 0.45, 0.0, 1.0) * PI);
		X.AddToTranslation(FVector(0, 0, Drop));
		const FVector Sc3 = X.GetScale3D();
		X.SetScale3D(FVector(Sc3.X, Sc3.Y, Sc3.Z * (U < 1.0f ? FMath::Min(1.0, 0.25 + 0.75 * U / 0.55) / Squash : 1.0)));
		B.FindOrAdd(Th.NewKey).Add(X);
	}
	(void)Core;
}

void AWbWorld::DrainRebuilds()
{
	TickGrow();     // game-age 2b: building sites and houses settling in, every frame
	if (!HasPendingRebuilds() || GFrameCounter <= QueuedFrame) { return; }     // never in the frame that built
	const double Budget = FWbTune::Get().F(TEXT("world.rebuild_budget_ms"), 3.0f) / 1000.0;
	const double T0 = FPlatformTime::Seconds();
	int32 Done = 0;
	const bool bLogTurn = Game && Game->Chain().Turn().bOn;     // measuring the turn's chunk rebuilds
	ON_SCOPE_EXIT { if (bLogTurn && Done > 0) { UE_LOG(LogWb, Display, TEXT("LogWb: turn: %d chunks rebuilt in %.1f ms at %.2f s"), Done, (FPlatformTime::Seconds() - T0) * 1000.0, Game->Chain().Turn().T); } };
	while (HasPendingRebuilds() && (Done == 0 || FPlatformTime::Seconds() - T0 < Budget))
	{
		if (PendingWorld.Num()) { const int32 C = PendingWorld[0]; PendingWorld.RemoveAt(0); BuildChunk(C % ChunksX, C / ChunksX); }
		else { const int32 C = PendingFields[0]; PendingFields.RemoveAt(0); if (Fields) { Fields->RebuildChunk(C); } }
		++Done;
	}
}

void AWbWorld::ReadLabels()
{
	Labels.Reset();
	for (const wbg::Town& T : Game->Core().towns())
	{
		FWbTownLabel L;
		L.Id = T.id;
		L.Name = UTF8_TO_TCHAR(T.name.c_str());
		L.World = Wb::ToUE(T.label_x, T.label_y, T.label_z);
		L.Size = T.size;
		L.Lo = FIntPoint(T.lo_x, T.lo_y);
		L.Hi = FIntPoint(T.hi_x, T.hi_y);
		Labels.Add(L);
	}
}

void AWbWorld::ApplyLivery(UInstancedStaticMeshComponent* Comp, UStaticMesh* M, int32 Set)
{
	// the notes of step night-world, "Liveries": each painted slot takes its default or one of its liveries, picked for this
	// set by different bits, so a street of one model is never one colour
	struct FSlot { const TCHAR* Name; TArray<const TCHAR*> Liveries; };
	static const FSlot Slots[] = {
		{ TEXT("tw_render"), { TEXT("white"), TEXT("ochre"), TEXT("pink"), TEXT("sage"), TEXT("grey") } },
		{ TEXT("tw_brick"), { TEXT("buff"), TEXT("dark"), TEXT("orange") } },
		{ TEXT("tw_door"), { TEXT("red"), TEXT("blue"), TEXT("black"), TEXT("brown"), TEXT("cream") } },
		{ TEXT("tw_shutter"), { TEXT("blue"), TEXT("red"), TEXT("grey"), TEXT("brown") } },
		{ TEXT("tw_awning"), { TEXT("red"), TEXT("blue"), TEXT("brown"), TEXT("ochre") } },
		// town-look: "slate" (a clay-roofed model under slate, twice: more grey roofs, as the target) where the art has it
		{ TEXT("tw_rooftile"), { TEXT("brown"), TEXT("orange"), TEXT("dark"), TEXT("slate"), TEXT("slate") } },
		{ TEXT("tw_slate"), { TEXT("purple"), TEXT("green"), TEXT("dark") } },
	};
	const TArray<FStaticMaterial>& Mats = M->GetStaticMaterials();
	for (int32 i = 0; i < Mats.Num(); ++i)
	{
		const FString SlotName = Mats[i].MaterialSlotName.ToString().ToLower();
		for (int32 k = 0; k < UE_ARRAY_COUNT(Slots); ++k)
		{
			if (!SlotName.StartsWith(Slots[k].Name)) { continue; }
			const int32 N = Slots[k].Liveries.Num() + 1;
			const int32 Pick = int32(Hash(Set, k, 0x51u) % uint32(N));
			if (Pick == 0) { break; }     // the default
			if (UMaterialInterface* Mi = Game->Assets().ArtMaterial(FName(*FString::Printf(TEXT("%s__%s"), Slots[k].Name, Slots[k].Liveries[Pick - 1]))))
			{
				Comp->SetMaterial(i, Mi);
			}
			break;
		}
	}
}

void AWbWorld::Fill(TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Set, const TMap<FName, TArray<FTransform>>& Batches)
{
	for (auto& KV : Set) { if (KV.Value) { KV.Value->ClearInstances(); } }
	for (const auto& KV : Batches)
	{
		TObjectPtr<UInstancedStaticMeshComponent>& Comp = Set.FindOrAdd(KV.Key);
		if (!Comp)
		{
			// "<mesh>#<k>": the mesh in livery set k (painted slots swapped for the art's MI_<slot>__<livery>)
			FString Base = KV.Key.ToString(), Livery;
			const bool bLivery = Base.Split(TEXT("#"), &Base, &Livery);
			UStaticMesh* M = PartMesh(Game, FName(*Base));
			if (!M) { continue; }
			Comp = NewObject<UInstancedStaticMeshComponent>(this);
			Comp->SetupAttachment(RootComponent);
			Comp->SetStaticMesh(M);
			if (bLivery) { ApplyLivery(Comp, M, FCString::Atoi(*Livery)); }
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetCastShadow(true);
			Comp->RegisterComponent();
			AllComponents.Add(Comp);
		}
		Comp->AddInstances(KV.Value, false, false, false);
	}
}

void AWbWorld::BuildChunk(int32 Cx, int32 Cy)
{
	const wbg::Core& Core = Game->Core();
	AWbLand* Land = Game->GetLand();
	const FWbTune& Tune = FWbTune::Get();
	const double Ts = Wb::TileUU, L = Wb::LevelUU;
	constexpr int32 G = 16;     // grid cells per tile side (1 m)

	// Roads: 6 m wide, a verge of 1.5 m that fades into the grass.
	const double RoadHalf = Tune.F(TEXT("road.width_m"), 6.0f) * 0.5 / 16.0, Verge = Tune.F(TEXT("road.verge_m"), 1.2f) / 16.0;
	const double RoadLift = Tune.F(TEXT("road.lift_cm"), 6.0f);
	// Rivers: banks from the tile's edge (BankHalf from the line) down to a bed DepthM deep; the water SurfaceM below
	// the land, so its visible width is where the bank rises above it.
	const double BankHalf = Tune.F(TEXT("river.bank_half"), 0.40f), BedHalf = Tune.F(TEXT("river.bed_half"), 0.18f);
	const double DepthUU = Tune.F(TEXT("river.depth_m"), 2.0f) * 100.0, SurfaceUU = Tune.F(TEXT("river.surface_m"), 0.9f) * 100.0;
	const double FlowFlat = Tune.F(TEXT("river.flow"), 0.06f), FlowRapid = Tune.F(TEXT("river.flow_rapid"), 0.28f);
	// day nature-look: gravel bars (how much they lift the bank's foot), the deeper colour in the middle, rocks in a rapid
	const double BarLift = Tune.F(TEXT("river.bar_lift"), 0.35f), DeepMid = Tune.F(TEXT("river.deep"), 0.45f);
	const int32 RapidRocks = int32(Tune.F(TEXT("river.rapid_rocks"), 6.0f));
	const double RvRockScale = Tune.F(TEXT("river.rock_scale"), 1.3f), RockSink = Tune.F(TEXT("river.rock_sink_cm"), 12.0f);
	const bool bArtRoad = RoadMat != nullptr;
	const bool bPlots = Tune.F(TEXT("town.plots"), 1.0f) >= 0.5f;                    // town-look
	const double RoadTrees = Tune.F(TEXT("road.trees"), 0.35f), Milestones = Tune.F(TEXT("road.milestones"), 0.12f);

	FSec Road[2], Bank, Water, Foam, Earth;
	TMap<FName, TArray<FTransform>> Inst;
	const int32 X0 = Cx * Chunk, Y0 = Cy * Chunk, X1 = FMath::Min(X0 + Chunk, W), Y1 = FMath::Min(Y0 + Chunk, H);
	for (int32 Y = Y0; Y < Y1; ++Y)
	{
		for (int32 X = X0; X < X1; ++X)
		{
			const wbg::Tile T = Core.tile(X, Y);
			// ---- town-look: the town's fabric on free tiles (gardens, allotments, an orchard, a yard, the green and its oak)
			if (bPlots && !T.river && !T.road && !T.house && !T.rocks)
			{
				double FaceDeg = 0.0;
				const uint8 Pk = PlotKind(Core, X, Y, &FaceDeg);
				if (Pk)
				{
					static const TCHAR* const PlotNames[8] = { nullptr, TEXT("tw_plot_gardens_a"), TEXT("tw_plot_gardens_b"), TEXT("tw_plot_allot"),
						TEXT("tw_plot_orchard"), TEXT("tw_plot_yard"), TEXT("tw_green"), TEXT("tw_plot_paddock") };
					const uint32 Ph = Hash(X, Y, 917u);
					const double Mirror = (Ph & 1) ? -1.0 : 1.0;
					const FTransform Xf(FRotator(0, Wb::YawFromMapDeg(FaceDeg), 0), Wb::ToUE(X + 0.5, Y + 0.5, double(Core.point(X, Y))), FVector(1.0, Mirror, 1.0));
					if (Game->Assets().HasArt(PlotNames[Pk])) { Inst.FindOrAdd(PlotNames[Pk]).Add(Xf); }
					if (Pk == 6)
					{
						// the green's big old tree (flora-3's oak), where the model's benches ring it: Blender (-2.5, 2.0)
						const FVector At = Xf.TransformPosition(FVector(-250.0, -200.0, 0.0));
						const double GreenS = Tune.F(TEXT("town.green_tree_scale"), 1.15f);
						Inst.FindOrAdd(TEXT("tree2_oak_a")).Add(FTransform(FRotator(0, Rand01(Ph >> 4) * 360.0, 0), At, FVector(GreenS)));
					}
				}
				continue;
			}
			if (!T.river && !T.road && !T.house && !T.rocks) { continue; }
			int32 h[4];
			if (Land) { Land->DrawnCorners(X, Y, h); }
			else { h[0] = Core.point(X, Y); h[1] = Core.point(X + 1, Y); h[2] = Core.point(X, Y + 1); h[3] = Core.point(X + 1, Y + 1); }
			const bool bSwNe = SplitSwNe(h);
			auto Ground = [&](double U, double V) { return TileHeight(h, U, V) * L; };

			// ---- houses and squares: the art's model facing its road
			if (T.house)
			{
				// game-age 2b: a building site is not a house yet (TickGrow draws the site), and a house that has just been
				// finished is settling in (TickGrow draws it until it stands, then this chunk does)
				FName M; FTransform Hx;
				const FGrowHouse* Rise = Rising.Find(FIntPoint(X, Y));
				const bool bTurn = bTurnHeld && TurnHouses.Contains(FIntPoint(X, Y));     // step 3: the turn's wave draws it
				if ((!Rise || Rise->bDone) && !bTurn && HouseInstance(X, Y, M, Hx)) { Inst.FindOrAdd(M).Add(Hx); }
			}

			// ---- rocks: a cluster by the tile's hash
			if (T.rocks && !T.house && !T.road && !T.river)
			{
				static const TCHAR* const RockNames[4] = { TEXT("sc_rock_a"), TEXT("sc_rock_b"), TEXT("sc_rock_c"), TEXT("sc_rock_d") };
				const wbg::Rocks Rk = Core.rocks(X, Y);
				// the core's cluster at its place, turn and scale; a second and third smaller one by the tile's hash
				// TTD's rocky tile reads at a glance: the core's cluster a little larger (the art's is about 10 m), and one
				// or two smaller ones round it
				const double RockScale = FWbTune::Get().F(TEXT("rocks.scale"), 1.15f);
				for (int32 k = 0; k < FMath::Clamp<int32>(Rk.count + 1, 2, 3); ++k)
				{
					const uint32 R = Hash(X, Y, 501u + k);
					const double Ang = Rand01(R) * 2.0 * PI;
					const double U = k == 0 ? Rk.px - X : 0.5 + 0.3 * FMath::Cos(Ang), V = k == 0 ? Rk.py - Y : 0.5 + 0.3 * FMath::Sin(Ang);
					const double Sc = (k == 0 ? Rk.scale : 0.6 + 0.3 * Rand01(R >> 17)) * RockScale;
					const double Yaw = k == 0 ? Rk.yaw_deg : Rand01(R >> 5) * 360.0;
					const int32 Var = (Rk.variant + k) % 4;
					Inst.FindOrAdd(RockNames[Var]).Add(FTransform(FRotator(0, Wb::YawFromMapDeg(Yaw), 0), FVector((X + U) * Ts, -(Y + V) * Ts, Ground(FMath::Clamp(U, 0.0, 1.0), FMath::Clamp(V, 0.0, 1.0)) - 10.0), FVector(Sc)));
				}
			}

			// ---- roads
			if (T.road)
			{
				const wbg::RoadTile Rd = Core.road(X, Y);
				if (Rd.links == 0) { continue; }
				const FStrip S = FStrip::Make(Rd.links, 0xFF, 0.16, Rd.dead_ends, 0.5 - RoadHalf - 0.04);
				FSec& Sec = Road[Rd.town_street ? 1 : 0];
				const uint32 Th = Hash(X, Y, 77u);
				// the grid, laid on the land
				FSv Pt[G + 1][G + 1];
				for (int32 j = 0; j <= G; ++j)
				{
					for (int32 i = 0; i <= G; ++i)
					{
						const double U = double(i) / G, V = double(j) / G;
						FSv& P = Pt[i][j];
						P.D = S.Dist(FVector2D(U, V), P.Flow);
						P.P = FVector((X + U) * Ts, -(Y + V) * Ts, Ground(U, V) + RoadLift);
						const double Dx = (Ground(FMath::Min(U + 0.03, 1.0), V) - Ground(FMath::Max(U - 0.03, 0.0), V)) / ((FMath::Min(U + 0.03, 1.0) - FMath::Max(U - 0.03, 0.0)) * Ts);
						const double Dy = (Ground(U, FMath::Min(V + 0.03, 1.0)) - Ground(U, FMath::Max(V - 0.03, 0.0))) / ((FMath::Min(V + 0.03, 1.0) - FMath::Max(V - 0.03, 0.0)) * Ts);
						P.N = FVector(-Dx, Dy, 1.0).GetSafeNormal();
					}
				}
				const double Outer = bArtRoad ? RoadHalf + Verge : RoadHalf;
				const FColor Plain = Rd.town_street ? FColor(126, 122, 116) : FColor(150, 136, 110);
				auto Emit = [&](TArray<FSv>& Poly)
				{
					if (Poly.Num() < 3) { return; }
					int32 Base = -1;
					for (int32 k = 0; k < Poly.Num(); ++k)
					{
						const FSv& V = Poly[k];
						const double Dm = V.D * 16.0;
						FColor Col = Plain;
						if (bArtRoad)
						{
							// R: across the strip (0 middle, 1 the verge's outer edge); G: the tile's own number; B: town; A: the
							// verge's fade (1 on the road)
							const double Across = FMath::Clamp(V.D / Outer, 0.0, 1.0);
							const double Fade = 1.0 - FMath::SmoothStep(RoadHalf, Outer, V.D);
							Col = FColor(uint8(Across * 255.0 + 0.5), uint8(Th & 255), Rd.town_street ? 255 : 0, uint8(Fade * 255.0 + 0.5));
						}
						// UV0.x: the distance across from the centre line in metres (M_TileRoad's wheel tracks, kerbs and pavements);
						// UV1: the world position in metres
						const int32 Ix = Sec.Add(V.P + FVector(0, 0, V.D > RoadHalf ? -2.0 : 0.0), V.N, FVector2D(Dm, 0.0), FVector2D(V.P.X / 100.0, V.P.Y / 100.0), Col);
						if (k == 0) { Base = Ix; }
					}
					for (int32 k = 1; k + 1 < Poly.Num(); ++k) { Sec.Tri(Base, Base + k, Base + k + 1); }
				};
				for (int32 j = 0; j < G; ++j)
				{
					for (int32 i = 0; i < G; ++i)
					{
						const FSv &A = Pt[i][j], &B = Pt[i + 1][j], &C = Pt[i][j + 1], &D = Pt[i + 1][j + 1];
						if (A.D > Outer && B.D > Outer && C.D > Outer && D.D > Outer) { continue; }
						TArray<FSv> Tris[2];
						if (bSwNe) { Tris[0] = { A, B, D }; Tris[1] = { A, D, C }; }
						else { Tris[0] = { A, B, C }; Tris[1] = { B, D, C }; }
						for (TArray<FSv>& Tr : Tris)
						{
							if (bArtRoad)
							{
								// the road and its verge as two pieces, so the road's edge is a clean line
								TArray<FSv> In = Tr, Out = Tr;
								ClipD(In, RoadHalf, 1.0);
								Emit(In);
								ClipD(Out, RoadHalf, -1.0);
								ClipD(Out, Outer, 1.0);
								Emit(Out);
							}
							else { ClipD(Tr, RoadHalf, 1.0); Emit(Tr); }
						}
					}
				}
				// a level crossing: the art's planks and gates, rail along X
				if (Rd.crossing)
				{
					Inst.FindOrAdd(TEXT("rd_crossing")).Add(FTransform(FRotator(0, Wb::YawFromMapDeg(Rd.crossing_yaw_deg), 0), Wb::ToUE(X + 0.5, Y + 0.5, Rd.z_mid)));
				}
				// street furniture along town streets and at country junctions (drawn only when the art is there)
				int32 NL = 0;
				for (int32 e = 0; e < 4; ++e) { NL += (Rd.links >> e) & 1; }
				const bool bStraight = (Rd.links == 3 || Rd.links == 12);
				if (bStraight && !Rd.crossing)
				{
					const bool bAlongX = Rd.links == 3;
					const double Side = (Th & 1) ? 1.0 : -1.0, Off = (RoadHalf + 0.06) * Side;
					auto Put = [&](const TCHAR* Name, double Along, double Yaw)
					{
						const double U = bAlongX ? Along : 0.5 + Off, V = bAlongX ? 0.5 + Off : Along;
						Inst.FindOrAdd(Name).Add(FTransform(FRotator(0, Yaw, 0), FVector((X + U) * Ts, -(Y + V) * Ts, Ground(U, V))));
					};
					const double Yaw = bAlongX ? (Side > 0 ? 90.0 : -90.0) : (Side > 0 ? 180.0 : 0.0);
					if (!Rd.town_street)
					{
						// town-look: a milestone now and then, and trees along the lane (a small lime or poplar on one side, kept
						// clear of anything built across that side)
						if (Rand01(Th >> 3) < Milestones)
						{
							const double MapYaw = bAlongX ? (Side > 0 ? 270.0 : 90.0) : (Side > 0 ? 180.0 : 0.0);
							Put(TEXT("rd_milestone"), 0.3 + 0.4 * Rand01(Th >> 11), Wb::YawFromMapDeg(MapYaw));
						}
						if (Rand01(Th >> 13) < RoadTrees)
						{
							const double Ts2 = (Th >> 21) & 1 ? 1.0 : -1.0;
							const int32 Nx = X + (bAlongX ? 0 : int32(Ts2)), Ny = Y + (bAlongX ? int32(Ts2) : 0);
							const wbg::Tile Nt = Core.tile(FMath::Clamp(Nx, 0, W - 1), FMath::Clamp(Ny, 0, H - 1));
							if (!Nt.pieces && !Nt.station && !Nt.depot && !Nt.house && !Nt.road && !Nt.water && !Nt.river)
							{
								const double Off2 = 0.5 + (RoadHalf + Verge + 0.07) * Ts2, Along = 0.2 + 0.6 * Rand01(Th >> 23);
								const double U = bAlongX ? Along : Off2, V = bAlongX ? Off2 : Along;
								const TCHAR* Tn = ((Th >> 27) & 3) == 0 ? TEXT("tree2_lime_c") : TEXT("tree2_poplar_c");
								if (Game->Assets().HasArt(Tn))
								{
									Inst.FindOrAdd(Tn).Add(FTransform(FRotator(0, Rand01(Th >> 5) * 360.0, 0), FVector((X + U) * Ts, -(Y + V) * Ts, Ground(U, V) - 5.0),
										FVector(0.8 + 0.2 * Rand01(Th >> 9))));
								}
							}
						}
					}
					if (Rd.town_street)
					{
						if ((X + Y) % 2 == 0) { Put(TEXT("rd_lamp"), 0.5, Yaw); }
						else if ((Th >> 8) % 7 == 0) { Put(TEXT("rd_cart"), 0.35 + 0.3 * Rand01(Th >> 12), Yaw); }
						else if ((Th >> 8) % 7 == 1) { Put(TEXT("rd_trough"), 0.3 + 0.4 * Rand01(Th >> 12), Yaw); }
					}
				}
				else if (!Rd.town_street && NL >= 3)
				{
					const double U = 0.5 + RoadHalf + 0.08, V = 0.5 + RoadHalf + 0.08;
					Inst.FindOrAdd(TEXT("rd_signpost")).Add(FTransform(FRotator(0, -45.0, 0), FVector((X + U) * Ts, -(Y + V) * Ts, Ground(U, V))));
				}
			}

			// ---- rivers: the channel (banks and bed) and the water
			if (T.river)
			{
				const wbg::RiverTile Rv = Core.river(X, Y);
				const FStrip S = FStrip::Make(Rv.links, Rv.out, 0.14);
				const bool bLake = h[0] == 0 && h[1] == 0 && h[2] == 0 && h[3] == 0;
				const double LakeZ = AWbLand::WaterLevel() * L;
				// The channel rises to the land where it meets a lake or the map's edge (no hole beside the lake's floor
				// or the edge's wall).
				bool bOpen[4];
				for (int32 e = 0; e < 4; ++e)
				{
					const int32 Nx = X + EdgeStep[e].X, Ny = Y + EdgeStep[e].Y;
					const bool bOutside = Nx < 0 || Ny < 0 || Nx >= W || Ny >= H;
					bOpen[e] = (Rv.links & (1 << e)) && (bOutside || Core.tile(Nx, Ny).water);
				}
				FSv Pt[G + 1][G + 1];
				for (int32 j = 0; j <= G; ++j)
				{
					for (int32 i = 0; i <= G; ++i)
					{
						const double U = double(i) / G, V = double(j) / G;
						FSv& P = Pt[i][j];
						P.D = RiverWarp(S.Dist(FVector2D(U, V), P.Flow), X + U, Y + V);    // day nature-look: banks that wander
						double Ease = 1.0;
						const double ToEdge[4] = { U, 1.0 - U, V, 1.0 - V };
						for (int32 e = 0; e < 4; ++e) { if (bOpen[e]) { Ease = FMath::Min(Ease, FMath::SmoothStep(0.0, 0.4, ToEdge[e])); } }
						P.Depth = DepthUU * (1.0 - FMath::SmoothStep(BedHalf, BankHalf, P.D)) * Ease;
						// day nature-look: a gravel bar lifts the bank's foot, so it reaches out into the water
						P.Depth *= 1.0 - BarLift * RiverBar(X + U, Y + V) * FMath::SmoothStep(BedHalf * 0.6, BankHalf, P.D);
						P.P = FVector((X + U) * Ts, -(Y + V) * Ts, Ground(U, V) - P.Depth);
					}
				}
				// normals of the banks from the grid
				for (int32 j = 0; j <= G; ++j)
				{
					for (int32 i = 0; i <= G; ++i)
					{
						const FSv& Xa = Pt[FMath::Max(i - 1, 0)][j]; const FSv& Xb = Pt[FMath::Min(i + 1, G)][j];
						const FSv& Ya = Pt[i][FMath::Max(j - 1, 0)]; const FSv& Yb = Pt[i][FMath::Min(j + 1, G)];
						FVector N = FVector::CrossProduct(Xb.P - Xa.P, Yb.P - Ya.P).GetSafeNormal();
						if (N.Z < 0.0) { N = -N; }
						Pt[i][j].N = N;
					}
				}
				// The banks: grass down to a lip EarthFromUU below the land, then the bare earth face down to the water (its
				// own section in the plain lit material: the land material shows no earth), cut along one clean line.
				const double EarthFromUU = FWbTune::Get().F(TEXT("river.earth_from_m"), 0.12f) * 100.0;
				// day nature-look: the bare face's lip wanders too (a grassy bank in places, a cut earth bank in others)
				const double LipVar = FWbTune::Get().F(TEXT("river.lip_var"), 0.8f);
				// day water: in patches the meadow comes down to the water (no bare face there: river.meadow)
				const double Meadow = Tune.F(TEXT("river.meadow"), 1.0f);
				auto Lip = [&](const FVector& Pp)
				{
					const double Lx = Pp.X / Ts, Ly = -Pp.Y / Ts;
					const double LipBase = FMath::Max(0.25, 1.0 + LipVar * (RvNoise(Lx / 0.7 + 1.7, Ly / 0.7, 80u) - 0.45) * 2.5);
					return LipBase * (1.0 + Meadow * 9.0 * FMath::SmoothStep(0.56, 0.74, RvNoise(Lx / 1.2 + 9.3, Ly / 1.2 + 2.2, 82u)));
				};
				for (int32 j = 0; j < G; ++j)
				{
					for (int32 i = 0; i < G; ++i)
					{
						FSv Q[4] = { Pt[i][j], Pt[i + 1][j], Pt[i][j + 1], Pt[i + 1][j + 1] };
						for (FSv& V : Q) { V.D = V.Depth / Lip(V.P); }      // cut by depth (day nature-look: over a wandering lip)
						TArray<FSv> Tris[2];
						if (bSwNe) { Tris[0] = { Q[0], Q[1], Q[3] }; Tris[1] = { Q[0], Q[3], Q[2] }; }
						else { Tris[0] = { Q[0], Q[1], Q[2] }; Tris[1] = { Q[1], Q[3], Q[2] }; }
						for (const TArray<FSv>& Tr : Tris)
						{
							TArray<FSv> Top = Tr, Face = Tr;
							ClipD(Top, EarthFromUU, 1.0);
							ClipD(Face, EarthFromUU, -1.0);
							if (Top.Num() >= 3)
							{
								const int32 Base = Bank.P.Num();
								for (const FSv& V : Top) { Bank.Add(V.P, V.N, FVector2D(V.P.X / Ts, V.P.Y / Ts), FVector2D(0, 0), Enc(Grass, 1.0f)); }
								for (int32 k = 1; k + 1 < Top.Num(); ++k) { Bank.Tri(Base, Base + k, Base + k + 1); }
							}
							if (Face.Num() >= 3)
							{
								const int32 Base = Earth.P.Num();
								for (const FSv& V : Face)
								{
									// dry brown earth at the lip, darker and wetter towards the water; a little sand under it
									const float Wet = float(FMath::Clamp((V.Depth - EarthFromUU) / FMath::Max(SurfaceUU - EarthFromUU, 1.0), 0.0, 1.0));
									const uint32 Hn = Hash(int32(V.P.X / 50.0), int32(V.P.Y / 50.0), 3u);
									const float Speck = 0.92f + 0.16f * float(Rand01(Hn));
									FLinearColor Cl = (V.Depth > SurfaceUU + 20.0 ? FLinearColor(0.24f, 0.20f, 0.14f) : FMath::Lerp(FLinearColor(0.20f, 0.145f, 0.085f), FLinearColor(0.10f, 0.075f, 0.05f), Wet)) * Speck;     // linear
									// day nature-look: grown-over banks (a muddy green) in places, pale gravel on the bars at the waterline
									const double Mx = V.P.X / Ts, My = -V.P.Y / Ts;
									const float Veg = float(FMath::SmoothStep(0.45, 0.7, RvNoise(Mx / 0.8 + 4.4, My / 0.8, 81u))) * (1.0f - Wet) * 0.8f;
									Cl = FMath::Lerp(Cl, FLinearColor(0.085f, 0.11f, 0.035f) * Speck, Veg);
									const float Bar = float(RiverBar(Mx, My)) * float(FMath::SmoothStep(0.2, 0.9, double(Wet)));
									Cl = FMath::Lerp(Cl, FLinearColor(0.30f, 0.27f, 0.21f) * (0.85f + 0.3f * float(Rand01(Hn >> 5))), Bar);
									Earth.Add(V.P, V.N, FVector2D(V.P.X / Ts, V.P.Y / Ts), FVector2D(0, 0), Cl.ToFColor(false));
								}
								for (int32 k = 1; k + 1 < Face.Num(); ++k) { Earth.Tri(Base, Base + k, Base + k + 1); }
							}
						}
					}
				}
				// the water: a surface over the channel, SurfaceUU under the land (at the lake's level where it joins
				// one), sloping with a rapid
				auto SurfaceZ = [&](double U, double V) { return bLake ? LakeZ : FMath::Max(Ground(U, V) - SurfaceUU, LakeZ); };
				// white water: streaks along the flow down a rapid, and at the foot of one on the flat tile below
				{
					bool bFoot = false;
					int32 FootEdge = 0;
					for (int32 e = 0; e < 4 && !Rv.rapid; ++e)
					{
						if (!((Rv.links >> e) & 1) || e == Rv.out) { continue; }
						const int32 Nx = X + EdgeStep[e].X, Ny = Y + EdgeStep[e].Y;
						if (Nx >= 0 && Ny >= 0 && Nx < W && Ny < H && Core.tile(Nx, Ny).river && Core.river(Nx, Ny).rapid) { bFoot = true; FootEdge = e; }
					}
					// day water: the old static streaks only with river.foam_quads 1 (the material draws the white water)
					if ((Rv.rapid || bFoot) && !(Rv.mouth && !Rv.rapid) && Tune.F(TEXT("river.foam_quads"), 0.0f) > 0.5f)
					{
						const int32 In = Rv.rapid ? (Rv.out ^ 1) : FootEdge;
						const FVector2D From = EdgeMid[In], Along = (FVector2D(0.5, 0.5) - From) * 2.0, Side(-Along.Y, Along.X);
						const int32 Count = int32((Rv.mouth ? 7 : Rv.rapid ? 22 : 10) * FWbTune::Get().F(TEXT("river.foam_count"), 1.0f));     // a mouth's lip into the lake: calmer (day nature-look: river.foam_count)
						for (int32 k = 0; k < Count; ++k)
						{
							const uint32 R = Hash(X, Y, 1201u + k);
							// long thin streaks, pointed at both ends (white water combed out by the flow)
							const double Lat = (Rand01(R) - 0.5) * 0.34, Wd = (0.008 + 0.016 * Rand01(R >> 4)) * (Rv.rapid ? 1.0 : 0.8) * FWbTune::Get().F(TEXT("river.foam_width"), 1.0f);
							const double T0 = Rv.rapid ? Rand01(R >> 8) * 0.6 : Rand01(R >> 8) * 0.12, Len = Rv.rapid ? 0.3 + 0.45 * Rand01(R >> 12) : 0.12 + 0.3 * Rand01(R >> 12);
							const double T1 = FMath::Min(T0 + Len, 1.0);
							const FVector2D P0 = From + Along * T0 + Side * Lat, P1 = From + Along * T1 + Side * Lat, Pm = (P0 + P1) * 0.5;
							const FVector2D Pts[4] = { P0, Pm + Side * Wd, P1, Pm - Side * Wd };
							const int32 Base = Foam.P.Num();
							for (const FVector2D& Q : Pts)
							{
								const double U = FMath::Clamp(Q.X, 0.0, 1.0), V = FMath::Clamp(Q.Y, 0.0, 1.0);
								Foam.Add(FVector((X + U) * Ts, -(Y + V) * Ts, SurfaceZ(U, V) + 3.0), FVector::UpVector, FVector2D(U, V), FVector2D(0, 0), FColor(214, 222, 220));
							}
							Foam.Tri(Base, Base + 1, Base + 2);
							Foam.Tri(Base, Base + 2, Base + 3);
						}
					}
				}
				// day nature-look: a rapid tumbles over boulders: rocks across its channel, half under water, and a few at
				// the foot of one; the white water runs past them
				{
					bool bFootTile = false;
					for (int32 e = 0; e < 4 && !Rv.rapid; ++e)
					{
						if (!((Rv.links >> e) & 1) || e == Rv.out) { continue; }
						const int32 Nx = X + EdgeStep[e].X, Ny = Y + EdgeStep[e].Y;
						if (Nx >= 0 && Ny >= 0 && Nx < W && Ny < H && Core.tile(Nx, Ny).river && Core.river(Nx, Ny).rapid) { bFootTile = true; }
					}
					const int32 Want = Rv.rapid && !Rv.mouth ? RapidRocks : bFootTile ? RapidRocks / 3 : 0;
					static const TCHAR* const Boulders[3] = { TEXT("cover_rock_a"), TEXT("cover_rock_b"), TEXT("cover_rock_c") };
					int32 Placed = 0;
					for (int32 k = 0; k < Want * 4 && Placed < Want; ++k)
					{
						const uint32 R = Hash(X, Y, 1401u + k);
						const double U = 0.1 + 0.8 * Rand01(R), V = 0.1 + 0.8 * Rand01(R >> 6);
						FVector2D Dir;
						const double D = RiverWarp(S.Dist(FVector2D(U, V), Dir), X + U, Y + V);
						if (D > BankHalf * 0.75) { continue; }
						const double Sc = RvRockScale * (0.7 + 0.7 * Rand01(R >> 12));
						Inst.FindOrAdd(Boulders[(R >> 18) % 3]).Add(FTransform(FRotator(0, Rand01(R >> 9) * 360.0, 0),
							FVector((X + U) * Ts, -(Y + V) * Ts, SurfaceZ(U, V) - RockSink * Sc), FVector(Sc)));
						++Placed;
					}
				}
				// day water: bushes on the bank's lip, leaning out over the water here and there (river.bank_bushes: the
				// chance of each of three; never under a bridge or on a tile with track)
				if (!T.under_bridge && T.pieces == 0 && !T.road)
				{
					const double BushP = Tune.F(TEXT("river.bank_bushes"), 0.3f);
					static const TCHAR* const Bushes[3] = { TEXT("cover_bush_a"), TEXT("cover_bush_b"), TEXT("cover_bush_c") };
					for (int32 kb = 0; kb < 3; ++kb)
					{
						if (Rand01(Hash(X, Y, 1501u + kb)) >= BushP) { continue; }
						for (int32 Try = 0; Try < 6; ++Try)
						{
							const uint32 Rt = Hash(X, Y, 1511u + kb * 7 + Try);
							const double Ub = 0.1 + 0.8 * Rand01(Rt), Vb = 0.1 + 0.8 * Rand01(Rt >> 7);
							FVector2D BDir;
							const double Db = RiverWarp(S.Dist(FVector2D(Ub, Vb), BDir), X + Ub, Y + Vb);
							if (Db < BankHalf * 0.82 || Db > BankHalf * 1.02) { continue; }
							const double Sb = 0.9 + 0.7 * Rand01(Rt >> 13);
							// on the lip, so the crown hangs out over the water
							Inst.FindOrAdd(Bushes[(Rt >> 19) % 3]).Add(FTransform(FRotator(0, Rand01(Rt >> 9) * 360.0, 0),
								FVector((X + Ub) * Ts, -(Y + Vb) * Ts, Ground(Ub, Vb) - 25.0), FVector(Sb)));
							break;
						}
					}
				}
				const double Speed = Rv.rapid ? FlowRapid : FlowFlat;
				// day water: the white water is drawn by the water's own material (M_LookWater), moving down the rapid and
				// spreading at its foot: vertex B = 1 - how white, UV1 = the way down (world axes). G is the bed's level / 2,
				// as the lakes give it (it was the foam amount, which the water read as a bed a few cm down: the rapid's
				// brown diamonds, the bed's colour interpolated over the grid's triangles).
				int32 WhiteIn = -1;
				if (Rv.rapid) { WhiteIn = Rv.out ^ 1; }
				else if (!Rv.mouth)
				{
					for (int32 e = 0; e < 4; ++e)
					{
						if (!((Rv.links >> e) & 1) || e == Rv.out) { continue; }
						const int32 Nx = X + EdgeStep[e].X, Ny = Y + EdgeStep[e].Y;
						if (Nx >= 0 && Ny >= 0 && Nx < W && Ny < H && Core.tile(Nx, Ny).river && Core.river(Nx, Ny).rapid) { WhiteIn = e; }
					}
				}
				const FVector2D WhiteFrom = WhiteIn >= 0 ? EdgeMid[WhiteIn] : FVector2D(0.5, 0.5);
				const FVector2D WhiteDir = WhiteIn >= 0 ? (FVector2D(0.5, 0.5) - WhiteFrom) * 2.0 : FVector2D(1.0, 0.0);
				const float WhiteOn = Tune.F(TEXT("river.rapid_white"), 1.0f), WhiteFoot = Tune.F(TEXT("river.rapid_white_foot"), 0.55f);
				const bool bRealBed = Tune.F(TEXT("river.water_depth"), 1.0f) > 0.5f;
				for (int32 j = 0; j < G; ++j)
				{
					for (int32 i = 0; i < G; ++i)
					{
						FSv Q[4] = { Pt[i][j], Pt[i + 1][j], Pt[i][j + 1], Pt[i + 1][j + 1] };
						if (Q[0].D > BankHalf && Q[1].D > BankHalf && Q[2].D > BankHalf && Q[3].D > BankHalf) { continue; }
						for (int32 k = 0; k < 4; ++k)
						{
							const double U = double(i + (k & 1)) / G, V = double(j + (k >> 1)) / G;
							Q[k].Bed = Q[k].P.Z;
							Q[k].P.Z = SurfaceZ(U, V);
						}
						TArray<FSv> Tris[2];
						if (bSwNe) { Tris[0] = { Q[0], Q[1], Q[3] }; Tris[1] = { Q[0], Q[3], Q[2] }; }
						else { Tris[0] = { Q[0], Q[1], Q[2] }; Tris[1] = { Q[1], Q[3], Q[2] }; }
						for (TArray<FSv>& Tr : Tris)
						{
							ClipD(Tr, BankHalf, 1.0);
							if (Tr.Num() < 3) { continue; }
							FVector Nf = [&]() { FVector N = FVector::CrossProduct(Tr[1].P - Tr[0].P, Tr[2].P - Tr[0].P).GetSafeNormal(); return N.Z < 0 ? -N : N; }();
							// day nature-look: a rapid's water shaded almost as if level, so its tilt (one level over a tile) does not
							// mirror a different sky and read as a dark square in the river
							Nf = FMath::Lerp(Nf, FVector::UpVector, double(FWbTune::Get().F(TEXT("river.rapid_level_light"), 0.85f))).GetSafeNormal();
							const int32 Base = Water.P.Num();
							for (const FSv& V : Tr)
							{
								// R: how far from the bank (the deeper colour in the middle); G: white water on a rapid
								const double Mid = FMath::Clamp(1.0 - V.D / BankHalf, 0.0, 1.0) * DeepMid / 0.45;   // day nature-look: river.deep
								double WhiteAmt = 0.0;
								FVector2D Way = V.Flow * Speed;
								if (WhiteIn >= 0 && WhiteOn > 0.0f)
								{
									// how far down the tile from the edge the water comes in by (0 .. 1)
									const FVector2D Muv(V.P.X / Ts - X, -V.P.Y / Ts - Y);
									const double Tt = FMath::Clamp(FVector2D::DotProduct(Muv - WhiteFrom, WhiteDir) / FMath::Max(WhiteDir.SizeSquared(), 1e-9), 0.0, 1.0);
									const double Across = FMath::Clamp(1.0 - V.D / BankHalf, 0.0, 1.0);
									WhiteAmt = Rv.rapid ? (0.7 + 0.3 * FMath::SmoothStep(0.0, 0.35, Tt)) * (0.55 + 0.45 * Across)
										: (1.0 - FMath::SmoothStep(0.0, double(WhiteFoot), Tt)) * 0.85 * (0.4 + 0.6 * Across);
									WhiteAmt *= WhiteOn;
									Way = FVector2D(WhiteDir.X, -WhiteDir.Y).GetSafeNormal() * (Rv.rapid ? 1.0 : 0.6);
								}
								const double BedLv = bRealBed ? FMath::Clamp(V.Bed / (2.0 * L), 0.0, 1.0) : 0.0;
								Water.Add(V.P, Nf, FVector2D(V.P.X / Ts, -V.P.Y / Ts), Way,
									FColor(uint8(Mid * 0.45 * 255.0), uint8(BedLv * 255.0 + 0.5), uint8((1.0 - FMath::Clamp(WhiteAmt, 0.0, 1.0)) * 255.0 + 0.5), 0));    // A 0: a river (the water's shore by depth)
							}
							for (int32 k = 1; k + 1 < Tr.Num(); ++k) { Water.Tri(Base, Base + k, Base + k + 1); }
						}
					}
				}
			}
		}
	}

	TObjectPtr<UProceduralMeshComponent>& Comp = Chunks[Cy * ChunksX + Cx];
	const bool bAny = Road[0].I.Num() || Road[1].I.Num() || Bank.I.Num() || Water.I.Num() || Foam.I.Num() || Earth.I.Num();
	if (!Comp && bAny)
	{
		Comp = NewObject<UProceduralMeshComponent>(this);
		Comp->SetupAttachment(RootComponent);
		Comp->bUseAsyncCooking = false;
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(true);
		Comp->RegisterComponent();
	}
	if (Comp)
	{
		const TArray<FVector2D> None;
		const TArray<FProcMeshTangent> NoTan;
		auto Put = [&](int32 Index, FSec& S, UMaterialInterface* M, bool bShadow)
		{
			if (S.I.Num() == 0) { Comp->ClearMeshSection(Index); return; }
			Comp->CreateMeshSection(Index, S.P, S.I, S.N, S.Uv0, S.Uv1, None, None, S.C, NoTan, false);
			Comp->SetMaterial(Index, M);
		};
		Put(0, Road[0], RoadMat ? RoadMat.Get() : PlainMat.Get(), false);
		Put(1, Road[1], RoadTownMat ? RoadTownMat.Get() : PlainMat.Get(), false);
		Put(2, Bank, GroundMat.Get(), true);
		Put(3, Water, WaterMat.Get(), false);
		// day nature-look: the white water opaque in the plain lit material (the translucent foam over the water showed the
		// bed's earth through it: brown streaks), off-white from its vertex colour (river.foam_opaque 0: the night's)
		Put(4, Foam, FWbTune::Get().F(TEXT("river.foam_opaque"), 1.0f) > 0.5f ? PlainMat.Get() : FoamMat.Get(), false);
		Put(5, Earth, PlainMat.Get(), true);
	}
	Fill(ChunkSets[Cy * ChunksX + Cx], Inst);
}

// -------------------------------------------------------------------------------------------------------- hand-offs

void AWbWorld::AddPreview(const wbg::Core& Ghost, const wbg::Result& R, TMap<FName, TArray<FTransform>>& Out)
{
	TSet<FIntPoint> Seen;
	auto Add = [&](int32 X, int32 Y)
	{
		if (Seen.Contains(FIntPoint(X, Y))) { return; }
		const wbg::Tile T = Ghost.tile(X, Y);
		if (!T.road) { return; }
		const wbg::RoadTile Rd = Ghost.road(X, Y);
		if (!Rd.crossing) { return; }
		Seen.Add(FIntPoint(X, Y));
		Out.FindOrAdd(TEXT("rd_crossing")).Add(FTransform(FRotator(0, Wb::YawFromMapDeg(Rd.crossing_yaw_deg), 0), Wb::ToUE(X + 0.5, Y + 0.5, Rd.z_mid)));
		// night-life: the crossing's gates (their own parts since 2026-11-22, swung by WbTownLife), open in the preview
		AWbTownLife::AddGates(FTransform(FRotator(0, Wb::YawFromMapDeg(Rd.crossing_yaw_deg), 0), Wb::ToUE(X + 0.5, Y + 0.5, Rd.z_mid)), Out);
	};
	for (const wbg::TileRef& T : R.crossings_added) { Add(T.x, T.y); }
	for (const wbg::PieceRef& P : R.pieces_added) { Add(P.x, P.y); }
}

void AWbWorld::RiverReedSpots(const UWbGame* Game, int32 X, int32 Y, TArray<FVector>& Out)
{
	const wbg::Core& Core = Game->Core();
	const wbg::Tile T = Core.tile(X, Y);
	if (!T.river || !Game->GetLand()) { return; }
	const wbg::RiverTile Rv = Core.river(X, Y);
	const FStrip S = FStrip::Make(Rv.links, Rv.out, 0.14);
	const FWbTune& Tune = FWbTune::Get();
	const double BankHalf = Tune.F(TEXT("river.bank_half"), 0.40f), BedHalf = Tune.F(TEXT("river.bed_half"), 0.18f);
	// where the bank meets the water: the distance whose depth is the water's (solved on the smoothstep once)
	const double DepthUU = Tune.F(TEXT("river.depth_m"), 2.0f) * 100.0, SurfaceUU = Tune.F(TEXT("river.surface_m"), 0.9f) * 100.0;
	double Edge = BankHalf;
	for (double D = BedHalf; D <= BankHalf; D += 0.005) { if (DepthUU * (1.0 - FMath::SmoothStep(BedHalf, BankHalf, D)) <= SurfaceUU) { Edge = D; break; } }
	int32 h[4];
	Game->GetLand()->DrawnCorners(X, Y, h);
	for (int32 k = 0; k < 24 && Out.Num() < 6; ++k)
	{
		const uint32 R = Hash(X, Y, 900u + k);
		const FVector2D P(0.05 + 0.9 * Rand01(R), 0.05 + 0.9 * Rand01(R >> 5));
		FVector2D Dir;
		const double D = RiverWarp(S.Dist(P, Dir), X + P.X, Y + P.Y);     // day nature-look: the banks as drawn
		if (FMath::Abs(D - Edge) > 0.06) { continue; }
		const double Z = TileHeight(h, P.X, P.Y) * Wb::LevelUU - DepthUU * (1.0 - FMath::SmoothStep(BedHalf, BankHalf, D));
		Out.Add(FVector(X + P.X, Y + P.Y, Z));
	}
}

// -------------------------------------------------------------------------------------------------------- options and the scripted player

int32 AWbWorld::ForceTowns = -1;
int32 AWbWorld::ForceRivers = -1;
int32 AWbWorld::ForceFields = -1;

void AWbWorld::ApplyOptions(wbg::Core& Core)
{
	const FWbTune& Tune = FWbTune::Get();
	const bool bTowns = ForceTowns >= 0 ? ForceTowns != 0 : Tune.F(TEXT("world.towns"), 1.0f) > 0.5f;
	const bool bRivers = ForceRivers >= 0 ? ForceRivers != 0 : Tune.F(TEXT("world.rivers"), 1.0f) > 0.5f;
	Core.set_world_options(bTowns, bRivers);
	// fields (night-fields, docs/rules/12-fields.md): farm fields with towns; tune.txt world.fields, the script's `world fields`
	Core.set_world_fields(ForceFields >= 0 ? ForceFields != 0 : Tune.F(TEXT("world.fields"), 1.0f) > 0.5f);
	// drawing tests only (no game state): -wbfakeworld or the script's `world fake 1`
	if (ForceFake < 0) { ForceFake = FParse::Param(FCommandLine::Get(), TEXT("wbfakeworld")) ? 1 : 0; }
	Core.debug_fake_world(ForceFake > 0);
	// 2a: camps, and a game instead of a sandbox (tune.txt world.camps); scripts get the older maps unless they ask
	// (`world camps 1`), so their fixed sites stay where they were
	// 3b: a New map chosen through the real input is the player's map, script or not (a long-play helper's new game
	// was the old map without camps, mines or works); maps made by script words keep the scripts' defaults
	const bool bScript = FCString::Strifind(FCommandLine::Get(), TEXT("wbscript=")) != nullptr && !bPlayerMap;
	bPlayerMap = false;
	Core.set_world_camps(ForceCamps >= 0 ? ForceCamps != 0 : !bScript && Tune.F(TEXT("world.camps"), 1.0f) > 0.5f);
	// 2b (game-age): coal pits and ore mines, and with them the first age's rules (tune.txt world.mines); scripts ask
	// for them (`world mines 1`), so step 2a's smokes play step 2a's game
	Core.set_world_mines(ForceMines >= 0 ? ForceMines != 0 : !bScript && Tune.F(TEXT("world.mines"), 1.0f) > 0.5f);
	// 3b (rule 25): works on the map, founding later (tune.txt world.works); scripts ask for it (`world works 1`)
	Core.set_world_works(ForceWorks >= 0 ? ForceWorks != 0 : !bScript && Tune.F(TEXT("world.works"), 1.0f) > 0.5f);
	// 3d (rule 28): towns ask (tune.txt world.demand, on for every new game; needs works); scripts ask (`world demand 1`)
	Core.set_world_demand(ForceDemand >= 0 ? ForceDemand != 0 : !bScript && Tune.F(TEXT("world.demand"), 1.0f) > 0.5f);
}
int32 AWbWorld::ForceWorks = -1;     // 3b
int32 AWbWorld::ForceDemand = -1;     // 3d
bool AWbWorld::bPlayerMap = false;     // 3b
int32 AWbWorld::ForceFake = -1;
int32 AWbWorld::ForceCamps = -1;     // 2a
int32 AWbWorld::ForceMines = -1;     // 2b

namespace
{
	bool Flat(const wbg::Core& C, int32 X, int32 Y, int32& OutH)
	{
		if (X < 0 || Y < 0 || X >= C.width() || Y >= C.height()) { return false; }
		const int32 A = C.point(X, Y);
		OutH = A;
		return A == C.point(X + 1, Y) && A == C.point(X, Y + 1) && A == C.point(X + 1, Y + 1);
	}
	/** Free land for track or a station: in the map, dry, nothing built, no scenery. */
	bool FreeLand(const wbg::Core& C, int32 X, int32 Y)
	{
		if (X < 0 || Y < 0 || X >= C.width() || Y >= C.height()) { return false; }
		const wbg::Tile T = C.tile(X, Y);
		return !T.water && !T.shore && !T.taken() && T.rocks == 0 && T.pieces == 0 && !T.bridge_head && !T.tunnel_mouth && !T.station && !T.depot && !T.under_bridge;
	}
}

bool AWbWorld::ScriptSite(UWbGame* Game, const FString& InWhat, FVector2D& Out)
{
	const wbg::Core& C = Game->Core();
	FString What = InWhat;
	int32 Nth = 0;
	FString Num;
	if (What.Split(TEXT("/"), &What, &Num)) { Nth = FCString::Atoi(*Num); }
	const bool bA = What.EndsWith(TEXT("_a")), bB = What.EndsWith(TEXT("_b"));
	if (bA || bB) { What.LeftChopInline(2); }
	const int32 Wd = C.width(), Ht = C.height();
	int32 Found = 0;
	// the largest town (by houses) first: its middle
	const std::vector<wbg::Town> Towns = C.towns();
	const wbg::Town* Big = nullptr;
	for (const wbg::Town& T : Towns) { if (!Big || T.houses > Big->houses) { Big = &T; } }
	if (What == TEXT("town"))
	{
		if (!Big) { return false; }
		Out = FVector2D(Big->cx + 0.5, Big->cy + 0.5);
		return true;
	}
	// town/<n>: the n-th town by id; hamlet, village: the first of that size (hamlet/1 the second)
	if (What == TEXT("hamlet") || What == TEXT("village") || What.StartsWith(TEXT("townid")))
	{
		int32 Seen = 0;
		for (const wbg::Town& T : Towns)
		{
			const bool bMatch = What == TEXT("hamlet") ? T.size == 0 : What == TEXT("village") ? T.size == 1 : int32(T.id) == FCString::Atoi(*What.Mid(6));
			if (!bMatch || Seen++ < Nth) { continue; }
			Out = FVector2D(T.cx + 0.5, T.cy + 0.5);
			return true;
		}
		return false;
	}
	for (int32 Y = 2; Y < Ht - 2; ++Y)
	{
		for (int32 X = 2; X < Wd - 2; ++X)
		{
			const wbg::Tile T = C.tile(X, Y);
			int32 Hc = 0;
			if (What == TEXT("river") || What == TEXT("rapid") || What == TEXT("rocks") || What == TEXT("mouth") || What == TEXT("spring"))
			{
				const bool bHit = What == TEXT("rocks") ? T.rocks > 0 : T.river && (What == TEXT("river") || (What == TEXT("rapid") ? C.river(X, Y).rapid : What == TEXT("spring") ? C.river(X, Y).spring : C.river(X, Y).mouth));
				if (!bHit || Found++ < Nth) { continue; }
				Out = FVector2D(X + 0.5, Y + 0.5);
				return true;
			}
			if (What == TEXT("house"))
			{
				// a house with free flat land on the side away from its road (track would run into it)
				if (!T.house) { continue; }
				const wbg::House Hs = C.house(X, Y);
				const int32 Back = Hs.facing ^ 1;
				const int32 Bx = X + EdgeStep[Back].X, By = Y + EdgeStep[Back].Y;
				int32 Hb = 0;
				if (!FreeLand(C, Bx, By) || !Flat(C, Bx, By, Hb) || !Flat(C, X, Y, Hc) || Hb != Hc) { continue; }
				if (Found++ < Nth) { continue; }
				Out = bB ? FVector2D(X + 0.5, Y + 0.5) : FVector2D(Bx + 0.5, By + 0.5);
				return true;
			}
			if (What == TEXT("road_cross") || What == TEXT("river_bridge"))
			{
				const bool bRoad = What == TEXT("road_cross");
				if (bRoad ? !T.road : !T.river) { continue; }
				uint8 Links = 0;
				if (bRoad) { const wbg::RoadTile Rd = C.road(X, Y); if (Rd.crossing || Rd.town_street) { continue; } Links = Rd.links; }
				else { const wbg::RiverTile Rv = C.river(X, Y); if (Rv.rapid) { continue; } Links = Rv.links; }
				if (Links != 3 && Links != 12) { continue; }
				if (bRoad && !Flat(C, X, Y, Hc)) { continue; }
				// across it: two free flat tiles each side at one height (track) or one each side (bridge heads)
				const FIntPoint Across = Links == 3 ? FIntPoint(0, 1) : FIntPoint(1, 0);
				const int32 Reach = bRoad ? 2 : 1;
				int32 H0 = -1;
				bool bOk = true;
				for (int32 S = -Reach; S <= Reach && bOk; ++S)
				{
					if (S == 0) { continue; }
					int32 Hs = 0;
					const int32 Tx = X + Across.X * S, Ty = Y + Across.Y * S;
					bOk = FreeLand(C, Tx, Ty) && Flat(C, Tx, Ty, Hs) && (H0 < 0 || Hs == H0) && (!bRoad || Hs == Hc);
					H0 = Hs;
				}
				if (!bOk) { continue; }
				if (Found++ < Nth) { continue; }
				const int32 S = bA ? -Reach : bB ? Reach : 0;
				Out = FVector2D(X + Across.X * S + 0.5, Y + Across.Y * S + 0.5);
				return true;
			}
			if (What == TEXT("town_station"))
			{
				// three free flat tiles in a W-E row at one height, as near the largest town's middle as can be
				continue;
			}
		}
	}
	if (What == TEXT("town_station") && Big)
	{
		double Best = 1e9;
		FIntPoint At(-1, -1);
		for (int32 Y = FMath::Max(1, Big->cy - 14); Y < FMath::Min(Ht - 1, Big->cy + 14); ++Y)
		{
			for (int32 X = FMath::Max(1, Big->cx - 14); X < FMath::Min(Wd - 4, Big->cx + 14); ++X)
			{
				int32 H0 = 0, H1 = 0, H2 = 0;
				if (!FreeLand(C, X, Y) || !FreeLand(C, X + 1, Y) || !FreeLand(C, X + 2, Y)) { continue; }
				if (!Flat(C, X, Y, H0) || !Flat(C, X + 1, Y, H1) || !Flat(C, X + 2, Y, H2) || H0 != H1 || H1 != H2) { continue; }
				const double D = FVector2D(X + 1 - Big->cx, Y - Big->cy).Size();
				if (D < 3.0 || D >= Best) { continue; }
				Best = D; At = FIntPoint(X, Y);
			}
		}
		if (At.X < 0) { return false; }
		Out = FVector2D(At.X + (bB ? 2.5 : 0.5), At.Y + 0.5);
		return true;
	}
	return false;
}

bool AWbWorld::ScriptExpect(UWbGame* Game, const TArray<FString>& A, bool& bOk, FString& Found)
{
	// expect world <what> [args]
	if (A.Num() < 3 || A[1] != TEXT("world")) { return false; }
	const wbg::Core& C = Game->Core();
	const FString W = A[2];
	auto I = [&](int32 k) { return A.Num() > k ? FCString::Atoi(*A[k]) : 0; };
	if (W == TEXT("towns_min")) { const int32 N = int32(C.towns().size()); bOk = N >= I(3); Found = FString::FromInt(N); return true; }
	if (W == TEXT("towns")) { const int32 N = int32(C.towns().size()); bOk = N == I(3); Found = FString::FromInt(N); return true; }
	if (W == TEXT("rivers_min") || W == TEXT("rivers") || W == TEXT("roads_min") || W == TEXT("houses_min"))
	{
		int32 N = 0;
		for (int32 Y = 0; Y < C.height(); ++Y)
		{
			for (int32 X = 0; X < C.width(); ++X)
			{
				const wbg::Tile T = C.tile(X, Y);
				N += W.StartsWith(TEXT("river")) ? T.river : W.StartsWith(TEXT("road")) ? T.road : T.house;
			}
		}
		bOk = W == TEXT("rivers") ? N == I(3) : N >= I(3);
		Found = FString::FromInt(N);
		return true;
	}
	if (W == TEXT("reason"))
	{
		// the last preview's or command's reason key
		const FWbTools& T = Game->Tools();
		const FString Key = UTF8_TO_TCHAR((T.bHasPreview ? T.Preview.key : T.LastExec.key).c_str());
		bOk = Key == (A.Num() > 3 ? A[3] : FString());
		Found = Key + TEXT(": ") + UTF8_TO_TCHAR((T.bHasPreview ? T.Preview.text : T.LastExec.text).c_str());
		return true;
	}
	if (W == TEXT("crossings_min"))
	{
		int32 N = 0;
		for (int32 Y = 0; Y < C.height(); ++Y) { for (int32 X = 0; X < C.width(); ++X) { if (C.tile(X, Y).road && C.road(X, Y).crossing) { ++N; } } }
		bOk = N >= I(3);
		Found = FString::FromInt(N);
		return true;
	}
	if (W == TEXT("bridges_min")) { const int32 N = int32(C.bridges().size()); bOk = N >= I(3); Found = FString::FromInt(N); return true; }
	if (W == TEXT("station_named_after_town"))
	{
		// the newest station's name begins with a town's name
		const std::vector<wbg::Station> St = C.stations();
		Found = St.empty() ? FString(TEXT("no station")) : FString(UTF8_TO_TCHAR(St.back().name.c_str()));
		bOk = false;
		for (const wbg::Town& T : C.towns()) { if (!St.empty() && Found.StartsWith(UTF8_TO_TCHAR(T.name.c_str()))) { bOk = true; } }
		return true;
	}
	if (W == TEXT("standins"))
	{
		// how many world parts are still drawn as stand-ins (logged; always ok)
		int32 N = 0;
		FString List;
		for (const FName& Nm : Game->Assets().StandInNames())
		{
			const FString S = Nm.ToString();
			if (S.StartsWith(TEXT("tw_")) || S.StartsWith(TEXT("sc_")) || S.StartsWith(TEXT("rd_"))) { ++N; List += S + TEXT(" "); }
		}
		bOk = true;
		Found = FString::Printf(TEXT("%d: %s"), N, *List);
		return true;
	}
	bOk = false;
	Found = TEXT("unknown world check");
	return true;
}
