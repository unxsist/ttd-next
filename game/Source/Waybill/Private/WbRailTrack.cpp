#include "WbRailTrack.h"
#include "WbProfile.h"
#include "wb/present/vec.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "GameFramework/Actor.h"
#include "WbTune.h"

#include "wb/track.h"
#include "wb/world.h"   // rail (the decades): platform_layer

namespace
{
	const FName PanelA(TEXT("track_panel_a")), PanelB(TEXT("track_panel_b")), PanelC(TEXT("track_panel_c"));
	const FName PanelDeck(TEXT("track_panel_deck_2m")), PanelPlatform(TEXT("track_panel_platform_2m"));
	const FName Bed(TEXT("track_bed_2m")), Rails(TEXT("track_rails_2m")), RailBare(TEXT("track_rail_bare_2m"));
	const FName Sleeper(TEXT("track_sleeper")), Timber(TEXT("track_sleeper_long")), Chair(TEXT("track_chair"));
	const FName Blades(TEXT("track_point_blades")), Frog(TEXT("track_frog")), CheckRail(TEXT("track_check_rail_2m"));
	// The track kit's second pass: a weedy, little-used panel for sidings, and a crossing of the angle the
	// simulation's 14 m turnouts really have (26 degrees; the first one was 16). Used when they are imported.
	const FName PanelSiding(TEXT("track_panel_siding_2m")), Frog26(TEXT("track_frog_26"));

	constexpr double RailTop = 0.45;        // above the track base
	constexpr double GaugeHalf = 0.7175;    // centre line to a gauge face
	constexpr double ChairX = 0.7625;       // centre line to the middle of a rail foot
	constexpr double SleeperPitch = 2.0 / 3.0;

	enum : uint8 { VarPlain = 0, VarDeck = 1, VarPlatformRight = 2, VarPlatformLeft = 3, VarHidden = 4, VarSiding = 5, VarGuideway = 6 };
	// rail (the decades): a maglev guideway (docs/core/api.md 17.3) is laid with the 2050 kit's beams and pylons.
	const FName GuidewayBeam(TEXT("guideway_beam_8m")), GuidewayPylon(TEXT("guideway_pylon"));
	// rail (the decades): the elevated guideway (docs/core/api.md 17.8): 16 m beams where the line is straight enough,
	// the pylon's foot (pile cap and collar) on the ground, ivy up one pylon in four that stands 7.5 m or more.
	const FName GuidewayBeam16(TEXT("guideway_beam_16m")), GuidewayFoot(TEXT("guideway_pylon_foot")), GuidewayIvy(TEXT("guideway_pylon_ivy"));
	// From 2040 the 2045 Swift guideway: white 16 m beams joining without a joint, an oval pylon cupping the beam, a plinth.
	const FName SwiftBeam(TEXT("guideway_2045_beam_16m")), SwiftPylon(TEXT("guideway_2045_pylon")), SwiftFoot(TEXT("guideway_2045_pylon_foot"));
	const FName StandInBox(TEXT("stand_in_box"));

	// The same rule as FWbLineside::PortalInset: where the portal face stands.
	double PortalInset(double CorePortalM) { return FMath::Max(CorePortalM - 2.5, 0.5); }

	uint32 Hash(uint32 A, uint32 B) { return HashCombineFast(GetTypeHash(A * 2654435761u), GetTypeHash(B + 0x9E3779B9u)); }
	double Frac01(uint32 H) { return double(H & 0xFFFFFF) / double(0x1000000); }
	/** A number for a place (to an eighth of a metre): what a part's random look hangs on, so it is the same whenever the part is laid again. */
	uint32 PlaceKey(const FVector& P) { return Hash(uint32(FMath::RoundToInt32(P.X * 8.0)), uint32(FMath::RoundToInt32(P.Y * 8.0)) + 0x51ED27u * uint32(FMath::RoundToInt32(P.Z * 8.0))); }

	/** The frame canted about the rail-top centre line (positive leans left). */
	FWbRailFrame Canted(const FWbRailFrame& F, double Bank)
	{
		FWbRailFrame R = F.AboutY(-Bank);
		R.O = F.O + F.Z * RailTop - R.Z * RailTop;
		return R;
	}
}

// ---- FWbRailCurve ---------------------------------------------------------------------------

void FWbRailCurve::Append(const wb::present::CentreLine& Line, bool bReversed)
{
	const int32 N = int32(Line.samples.size());
	if (N == 0) { return; }
	const double Base = Length();
	const double Total = Line.samples.back().dist;
	for (int32 k = 0; k < N; ++k)
	{
		const wb::present::RailSample& Smp = Line.samples[size_t(bReversed ? N - 1 - k : k)];
		const double D = Base + (bReversed ? Total - Smp.dist : Smp.dist);
		const FVector Pos(Smp.pos.x, Smp.pos.y, Smp.pos.z);
		if (S.Num() && D - S.Last() < 1e-6) { continue; }   // the shared point of two joined lines
		S.Add(D);
		P.Add(Pos);
		const FVector Tan(Smp.tangent.x, Smp.tangent.y, Smp.tangent.z);
		T.Add(bReversed ? -Tan : Tan);
		Bank.Add(bReversed ? -Smp.bank : Smp.bank);
		Layer.Add(Smp.layer);
	}
}

void FWbRailCurve::At(double Dist, FVector& OutPos, FVector& OutTan, double& OutBank) const
{
	const int32 N = S.Num();
	if (N == 0) { OutPos = FVector::ZeroVector; OutTan = FVector::ForwardVector; OutBank = 0.0; return; }
	if (Dist <= S[0]) { OutPos = P[0] + T[0] * (Dist - S[0]); OutTan = T[0]; OutBank = Bank[0]; return; }
	if (Dist >= S[N - 1]) { OutPos = P[N - 1] + T[N - 1] * (Dist - S[N - 1]); OutTan = T[N - 1]; OutBank = Bank[N - 1]; return; }
	const int32 Hi = FMath::Clamp(Algo::UpperBound(S, Dist), 1, N - 1);
	const int32 Lo = Hi - 1;
	const double U = (Dist - S[Lo]) / FMath::Max(S[Hi] - S[Lo], 1e-9);
	// A circular arc through both points, as the line is one: the chord's sagitta would show as a kink between panels on a tight curve.
	const FVector Chord = P[Hi] - P[Lo];
	const double H0 = Heading(Lo), H1 = Heading(Hi);
	const double Turn = FMath::FindDeltaAngleRadians(H0, H1);
	OutTan = FMath::Lerp(T[Lo], T[Hi], U).GetSafeNormal();
	OutPos = FMath::Lerp(P[Lo], P[Hi], U);
	if (FMath::Abs(Turn) > 1e-5)
	{
		const double Len = S[Hi] - S[Lo];
		const double R = Len / Turn;
		const double A = Turn * U;
		const FVector2D D0(FMath::Cos(H0), FMath::Sin(H0)), N0(-D0.Y, D0.X);
		const FVector2D Q = FVector2D(P[Lo].X, P[Lo].Y) + D0 * (R * FMath::Sin(A)) + N0 * (R * (1.0 - FMath::Cos(A)));
		OutPos.X = Q.X;
		OutPos.Y = Q.Y;
		const double Hd = H0 + A;
		const double Flat = FMath::Sqrt(FMath::Max(1.0 - OutTan.Z * OutTan.Z, 0.0));
		OutTan.X = FMath::Cos(Hd) * Flat;
		OutTan.Y = FMath::Sin(Hd) * Flat;
	}
	OutBank = FMath::Lerp(double(Bank[Lo]), double(Bank[Hi]), U);
}

FWbRailFrame FWbRailCurve::FrameAt(double Dist) const
{
	FVector Pos, Tan;
	double B = 0.0;
	At(Dist, Pos, Tan, B);
	return FWbRailFrame::Along(Pos, Tan, FVector::UpVector);
}

double FWbRailCurve::Offset(const FVector& Point, double* OutDist) const
{
	double Best = TNumericLimits<double>::Max(), BestOffset = 0.0, BestDist = 0.0;
	for (int32 i = 0; i + 1 < S.Num(); ++i)
	{
		const FVector2D A(P[i].X, P[i].Y), B(P[i + 1].X, P[i + 1].Y), Q(Point.X, Point.Y);
		const FVector2D AB = B - A;
		const double Len2 = AB.SizeSquared();
		const double U = Len2 > 1e-12 ? FMath::Clamp(FVector2D::DotProduct(Q - A, AB) / Len2, 0.0, 1.0) : 0.0;
		const FVector2D C = A + AB * U;
		const double D2 = (Q - C).SizeSquared();
		if (D2 < Best)
		{
			Best = D2;
			// Right of travel is (dy, -dx).
			BestOffset = FVector2D::DotProduct(Q - C, FVector2D(AB.Y, -AB.X).GetSafeNormal());
			BestDist = S[i] + (S[i + 1] - S[i]) * U;
		}
	}
	if (OutDist) { *OutDist = BestDist; }
	return BestOffset;
}

// ---- Parts ----------------------------------------------------------------------------------

void FWbRailTrack::AddPart(FName Mesh, const FWbRailFrame& Frame, bool bMirror, double Kh, double Kv, double Cant0, double Cant1, double Length, double PartLength, uint32 Seed)
{
	FWbRailBatch& Batch = Batches.FindOrAdd(Mesh);
	Batch.Transforms.Add(Frame.ToUE(FVector::ZeroVector, bMirror));
	const double Sign = bMirror ? -1.0 : 1.0;
	const double Rate = Length > 1e-6 ? (Cant1 - Cant0) / Length : 0.0;
	const float Shade = float(0.955 + 0.09 * Frac01(Hash(Seed, 77)));
	Batch.Custom.Append({ float(Frac01(Hash(Seed, 11))), Shade, float(Kh * Sign), float(Kv), float(Cant0 * Sign), float(Rate * Sign), float(Length / PartLength) });
}

void FWbRailTrack::AddRigid(FName Mesh, const FWbRailFrame& Frame, bool bMirror, uint32 Seed, const FVector& Scale)
{
	FWbRailBatch& Batch = Batches.FindOrAdd(Mesh);
	FTransform Xf = Frame.ToUE(FVector::ZeroVector, bMirror);
	Xf.SetScale3D(Xf.GetScale3D() * Scale);
	Batch.Transforms.Add(Xf);
	const float Shade = float(0.94 + 0.12 * Frac01(Hash(Seed, 78)));
	Batch.Custom.Append({ float(Frac01(Hash(Seed, 12))), Shade, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f });
}

void FWbRailTrack::AddSplinePart(FName Mesh, const FVector& P0, const FVector& T0, const FVector& P1, const FVector& T1, double Length)
{
	// The comparison technique of spike 2: one component per part, deformed by the engine's spline mesh code.
	// The imported parts run toward their local -Y, so the spline is given end first.
	UStaticMesh* Asset = WbRail::FindMesh(Mesh);
	if (!Asset || !BuildOwner) { return; }
	const auto Flip = [](const FVector& V) { return FVector(V.X, -V.Y, V.Z); };
	USplineMeshComponent* C = NewObject<USplineMeshComponent>(BuildOwner);
	C->SetMobility(EComponentMobility::Static);
	C->SetStaticMesh(Asset);
	C->SetForwardAxis(ESplineMeshAxis::Y, false);
	C->SetSplineUpDir(FVector::UpVector, false);
	C->SetStartAndEnd(WbRail::ToUE(P1), -Flip(T1) * Length * 100.0, WbRail::ToUE(P0), -Flip(T0) * Length * 100.0, false);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCanEverAffectNavigation(false);
	C->SetupAttachment(BuildOwner->GetRootComponent());
	C->RegisterComponent();
	SplineParts.Add(C);
	++Stats.SplineComponents;
}

uint8 FWbRailTrack::VariantAt(const wb::Map& Map, const FVector& Mid, const FVector& Tan, uint8 LayerA, uint8 LayerB) const
{
	const int32 Tx = FMath::FloorToInt32(Mid.X / 8.0), Ty = FMath::FloorToInt32(Mid.Y / 8.0);
	if (!Map.has_tile(Tx, Ty)) { return VarPlain; }
	const wb::Tile& Tile = Map.tile(Tx, Ty);
	if (LayerA == wb::kLayerTunnel || LayerB == wb::kLayerTunnel)
	{
		// Inside the bore nothing is drawn: the portal ends in a black wall 6 m in.
		for (const wb::present::StructureRun& Run : Tunnels)
		{
			const bool bEW = Run.axis == wb::kAxisEW;
			const double Len = Run.tiles * 8.0;
			const double D = bEW ? Mid.X - Run.x * 8.0 : Mid.Y - Run.y * 8.0;
			const double Across = bEW ? Mid.Y - (Run.y + 0.5) * 8.0 : Mid.X - (Run.x + 0.5) * 8.0;
			if (D >= 0.0 && D <= Len && FMath::Abs(Across) < 2.0)
			{
				return (D > PortalInset(Run.portal_a_m) + 5.5 && D < Len - PortalInset(Run.portal_b_m) - 5.5) ? VarHidden : VarPlain;
			}
		}
		return VarPlain;
	}
	if (LayerA == wb::kLayerGuide || LayerB == wb::kLayerGuide) { return VarGuideway; }   // rail (the decades): the elevated guideway's own layer
	if (wb::rail_of(Tile, LayerA) == wb::kRailMaglev) { return VarGuideway; }   // rail (the decades)
	if ((LayerA == wb::kLayerBridge || LayerB == wb::kLayerBridge) && Tile.bridge != wb::kAxisNone) { return VarDeck; }
	const uint8 Platforms = Tile.flags & (wb::kTilePlatformA | wb::kTilePlatformB);
	// A station tile without a platform is a siding that trains stand on (the goods loop).
	if (Platforms == 0 && Tile.station != 0) { return VarSiding; }
	if (Platforms == 0 || Tile.station == 0) { return VarPlain; }
	if (Platforms == (wb::kTilePlatformA | wb::kTilePlatformB)) { return VarDeck; }
	// A is the west side of a north-south track, the south side of an east-west one.
	const bool bNS = FMath::Abs(Tan.Y) > FMath::Abs(Tan.X);
	FVector2D Side = bNS ? FVector2D(-1, 0) : FVector2D(0, -1);
	if (Platforms == wb::kTilePlatformB) { Side = -Side; }
	const FVector2D Right(Tan.Y, -Tan.X);
	return FVector2D::DotProduct(Side, Right) > 0.0 ? VarPlatformRight : VarPlatformLeft;
}

void FWbRailTrack::LayAlong(const FWbRailCurve& Curve, double From, double To, FName Mesh, bool bMirror, double PartLength, uint32 Seed, bool bVary)
{
	if (To - From < 0.02 || Curve.S.Num() < 2) { return; }
	// Break where the curvature changes, so every part is one arc and its ends meet the next exactly.
	TArray<double> Cuts;
	Cuts.Add(From);
	double PrevK = 0.0;
	bool bHavePrev = false;
	for (int32 i = 0; i + 1 < Curve.S.Num(); ++i)
	{
		const double Ds = Curve.S[i + 1] - Curve.S[i];
		if (Ds < 1e-6) { continue; }
		double K = FMath::FindDeltaAngleRadians(Curve.Heading(i), Curve.Heading(i + 1)) / Ds;
		if (FMath::Abs(K) < 2e-4) { K = 0.0; }
		if (bHavePrev && FMath::Abs(K - PrevK) > 0.002 + 0.03 * FMath::Abs(PrevK) && Curve.S[i] > From + 0.05 && Curve.S[i] < To - 0.05) { Cuts.Add(Curve.S[i]); }
		PrevK = K;
		bHavePrev = true;
	}
	Cuts.Add(To);
	int32 Index = 0;
	for (int32 c = 0; c + 1 < Cuts.Num(); ++c)
	{
		const double A = Cuts[c], B = Cuts[c + 1], L = B - A;
		const int32 N = FMath::Max(1, FMath::RoundToInt32(L / PartLength));
		const double Lp = L / N;
		for (int32 j = 0; j < N; ++j, ++Index)
		{
			const double S0 = A + j * Lp, S1 = S0 + Lp;
			FVector P0, T0, P1, T1;
			double B0 = 0.0, B1 = 0.0;
			Curve.At(S0, P0, T0, B0);
			Curve.At(S1, P1, T1, B1);
			const double Kh = FMath::FindDeltaAngleRadians(FMath::Atan2(T0.Y, T0.X), FMath::Atan2(T1.Y, T1.X)) / Lp;
			const double Slope = FMath::Sqrt(FMath::Max(1.0 - T0.Z * T0.Z, 1e-6));
			const double Kv = (FMath::Asin(FMath::Clamp(T1.Z, -1.0, 1.0)) - FMath::Asin(FMath::Clamp(T0.Z, -1.0, 1.0))) / Lp;
			FName Use = Mesh;
			const uint32 H = Hash(PlaceKey(P0), Seed);
			if (bVary)
			{
				// One panel in five carries a rail joint; never two in a row (every other panel along the
				// line's main compass axis may, so the rule holds wherever the line begins).
				const uint32 Pick = H % 10;
				const bool bAlongX = FMath::Abs(T0.X) > FMath::Abs(T0.Y);
				const double Step = FMath::Max(Lp * FMath::Max(FMath::Abs(T0.X), FMath::Abs(T0.Y)), 0.25);
				const bool bEven = (FMath::RoundToInt64((bAlongX ? P0.X : P0.Y) / Step) & 1) == 0;
				Use = (Pick < 2 && bEven) ? PanelC : (Pick < 6 ? PanelA : PanelB);
			}
			if (Technique == 1 && !bMirror) { AddSplinePart(Use, P0, T0, P1, T1, Lp / Slope); }
			else { AddPart(Use, FWbRailFrame::Along(P0, T0, FVector::UpVector), bMirror, Kh, Kv, B0, B1, Lp / Slope, PartLength, H); }
		}
	}
}

void FWbRailTrack::BuildPlain(const FWbRailCurve& Curve, double From, double To, const wb::Map& Map, uint32 Seed)
{
	if (To - From < 0.02 || Curve.S.Num() < 2) { return; }
	// Runs of one variant (plain, deck, platform side, hidden in a tunnel); variants change at tile edges.
	struct FSpan { double A, B; uint8 Variant; };
	TArray<FSpan> Spans;
	TArray<double> Stops;
	Stops.Add(From);
	for (int32 i = 0; i < Curve.S.Num(); ++i) { if (Curve.S[i] > From + 1e-4 && Curve.S[i] < To - 1e-4) { Stops.Add(Curve.S[i]); } }
	Stops.Add(To);
	for (int32 i = 0; i + 1 < Stops.Num(); ++i)
	{
		FVector Pm, Tm;
		double Bm = 0.0;
		Curve.At(0.5 * (Stops[i] + Stops[i + 1]), Pm, Tm, Bm);
		const int32 Near = FMath::Clamp(Algo::UpperBound(Curve.S, 0.5 * (Stops[i] + Stops[i + 1])), 1, Curve.S.Num() - 1);
		const uint8 Variant = VariantAt(Map, Pm, Tm, Curve.Layer[Near - 1], Curve.Layer[Near]);
		if (Spans.Num() && Spans.Last().Variant == Variant) { Spans.Last().B = Stops[i + 1]; }
		else { Spans.Add({ Stops[i], Stops[i + 1], Variant }); }
	}
	const double TightK = 1.0 / FWbTune::Get().F(TEXT("rail.parts_below_radius_m"), 10.0f);
	for (const FSpan& Span : Spans)
	{
		if (Span.Variant == VarHidden) { continue; }
		Stats.Metres += Span.B - Span.A;
		if (Span.Variant == VarGuideway)
		{
			// rail (the decades): 8 m beams as chords along the line, their running surface at the rail top; a pylon under
			// every other joint where the guideway is on a bridge (its shaft runs on down into the ground).
			const double Len = Span.B - Span.A;
			const int32 N = FMath::Max(1, FMath::RoundToInt32(Len / 8.0));
			const FVector Lift(0.0, 0.0, wb::present::kRailTopM);
			const bool bLong = WbRail::FindMesh(GuidewayBeam16) != nullptr;
			if (IsSwiftYear(Year) && WbRail::FindMesh(SwiftBeam) != nullptr)
			{
				// The Swift's beams: 16 m chords along the line (a 400 m curve bows 8 cm from them).
				const int32 N16 = FMath::Max(1, FMath::RoundToInt32(Len / 16.0));
				for (int32 j = 0; j < N16; ++j)
				{
					FVector P0, T0, P1, T1;
					double B0 = 0.0, B1 = 0.0;
					Curve.At(Span.A + Len * j / N16, P0, T0, B0);
					Curve.At(Span.A + Len * (j + 1) / N16, P1, T1, B1);
					const double Stretch = FVector::Dist(P0, P1) / 16.0;
					AddRigid(SwiftBeam, FWbRailFrame::Along((P0 + P1) * 0.5 + Lift, (P1 - P0).GetSafeNormal(), FVector::UpVector), false, Hash(PlaceKey(P0), 11u), FVector(1.0, Stretch, 1.0));
				}
				continue;
			}
			for (int32 j = 0; j < N; ++j)
			{
				FVector P0, T0, P1, T1;
				double B0 = 0.0, B1 = 0.0;
				Curve.At(Span.A + Len * j / N, P0, T0, B0);
				Curve.At(Span.A + Len * (j + 1) / N, P1, T1, B1);
				if (bLong && j + 1 < N)
				{
					// Two eighths in one 16 m beam where the line keeps within 4 cm of its chord.
					FVector P2, T2, PM, TM;
					double B2 = 0.0, BM = 0.0;
					Curve.At(Span.A + Len * (j + 2) / N, P2, T2, B2);
					Curve.At(Span.A + Len * (j + 1) / N, PM, TM, BM);
					if (FMath::PointDistToSegment(PM, P0, P2) < 0.04)
					{
						AddRigid(GuidewayBeam16, FWbRailFrame::Along((P0 + P2) * 0.5 + Lift, (P2 - P0).GetSafeNormal(), FVector::UpVector), false, Hash(PlaceKey(P0), 11u));
						++j;
						continue;
					}
				}
				const FVector Dir = (P1 - P0).GetSafeNormal();
				AddRigid(GuidewayBeam, FWbRailFrame::Along((P0 + P1) * 0.5 + Lift, Dir, FVector::UpVector), false, Hash(PlaceKey(P0), 11u));
				const int32 Tx = FMath::FloorToInt32(P0.X / 8.0), Ty = FMath::FloorToInt32(P0.Y / 8.0);
				if ((j & 1) == 0 && Map.has_tile(Tx, Ty) && Map.tile(Tx, Ty).bridge != wb::kAxisNone)
				{
					AddRigid(GuidewayPylon, FWbRailFrame::Along(P0 + Lift, FVector(Dir.X, Dir.Y, 0.0).GetSafeNormal(), FVector::UpVector), false, Hash(PlaceKey(P0), 12u));
				}
			}
			continue;
		}
		// Sidings (a line that ends at a buffer stop, a station road without a platform) are plain line laid with the siding panel.
		const bool bSiding = bHaveSidingPanel && (bSidingLine || Span.Variant == VarSiding);
		if (Span.Variant != VarPlain && Span.Variant != VarSiding)
		{
			const bool bPlatform = Span.Variant == VarPlatformRight || Span.Variant == VarPlatformLeft;
			LayAlong(Curve, Span.A, Span.B, bPlatform ? PanelPlatform : PanelDeck, Span.Variant == VarPlatformLeft, 2.0, 3u);
			continue;
		}
		// Plain line. Where the curve is tight a whole panel would squeeze its sleepers into wedges, so there
		// the line is made of parts: bed and rails bent, sleepers placed square, one by one.
		TArray<double> Cuts;
		TArray<bool> Tight;
		Cuts.Add(Span.A);
		bool bTight = false, bFirst = true;
		for (int32 i = 0; i + 1 < Curve.S.Num(); ++i)
		{
			const double Mid = 0.5 * (Curve.S[i] + Curve.S[i + 1]);
			if (Mid < Span.A || Mid > Span.B) { continue; }
			const double Ds = Curve.S[i + 1] - Curve.S[i];
			const bool bT = Ds > 1e-6 && FMath::Abs(FMath::FindDeltaAngleRadians(Curve.Heading(i), Curve.Heading(i + 1)) / Ds) > TightK;
			if (bFirst) { bTight = bT; bFirst = false; }
			else if (bT != bTight) { Cuts.Add(FMath::Clamp(Curve.S[i], Span.A, Span.B)); Tight.Add(bTight); bTight = bT; }
		}
		Cuts.Add(Span.B);
		Tight.Add(bTight);
		for (int32 c = 0; c + 1 < Cuts.Num(); ++c)
		{
			const double A = Cuts[c], B = Cuts[c + 1];
			const uint32 H = 5u;   // a salt per kind of part; the place does the rest (LayAlong)
			if (!Tight[c])
			{
				LayAlong(Curve, A, B, bSiding ? PanelSiding : PanelA, false, 2.0, H, !bSiding);
				continue;
			}
			LayAlong(Curve, A, B, Bed, false, 2.0, H);
			LayAlong(Curve, A, B, Rails, false, 2.0, H + 1);
			const int32 N = FMath::Max(1, FMath::RoundToInt32((B - A) / SleeperPitch));
			const double Pitch = (B - A) / N;
			for (int32 j = 0; j < N; ++j)
			{
				FVector Pos, Tan;
				double Bank = 0.0;
				Curve.At(A + (j + 0.5) * Pitch, Pos, Tan, Bank);
				AddRigid(Sleeper, Canted(FWbRailFrame::Along(Pos, Tan, FVector::UpVector), Bank), false, Hash(PlaceKey(Pos), 9u));
			}
		}
	}
}

// ---- Junctions ------------------------------------------------------------------------------
//
// A turnout is built from parts, as docs/art/review/track/track-system.md describes: the bed
// under both roads, long timbers across both while they are close, four rails cut where the
// inner two cross, the blades at the toe, the common crossing where the gauge faces meet, and
// a check rail opposite it on each outer rail.
void FWbRailTrack::BuildJunction(const wb::Map& Map, const wb::present::TrackGeometry& Geometry, const wb::present::Junction& Junction, TMap<int32, FVector2D>& Trim)
{
	// Pair up the ways through the node that share their stem (the piece on the toe side).
	for (int32 a = 0; a < int32(Junction.branches.size()); ++a)
	{
		for (int32 b = a + 1; b < int32(Junction.branches.size()); ++b)
		{
			const wb::present::JunctionBranch& Ba = Junction.branches[size_t(a)];
			const wb::present::JunctionBranch& Bb = Junction.branches[size_t(b)];
			if (Ba.line == 0xFFFFFFFFu || Bb.line == 0xFFFFFFFFu) { continue; }
			// Each way has two legs, both written as pieces directed toward the node.
			const wb::PieceRef LegsA[2] = { Ba.from, wb::ref_reverse(Ba.to) };
			const wb::PieceRef LegsB[2] = { Bb.from, wb::ref_reverse(Bb.to) };
			int32 StemA = -1, StemB = -1;
			for (int32 i = 0; i < 2; ++i) { for (int32 j = 0; j < 2; ++j) { if (LegsA[i] == LegsB[j]) { StemA = i; StemB = j; } } }
			if (StemA < 0) { continue; }
			// Road 0 is the straighter one. Both curves run from the toe outward.
			const bool bSwap = FMath::Abs(Ba.turn) > FMath::Abs(Bb.turn);
			const wb::present::JunctionBranch* Branch[2] = { bSwap ? &Bb : &Ba, bSwap ? &Ba : &Bb };
			const bool bReversed[2] = { (bSwap ? StemB : StemA) == 1, (bSwap ? StemA : StemB) == 1 };
			FWbRailCurve Road[2];
			double ConnLen[2] = { 0.0, 0.0 };
			int32 Attached[2] = { -1, -1 };
			bool bAttachedAtStart[2] = { true, true };
			for (int32 r = 0; r < 2; ++r)
			{
				Road[r].Append(Geometry.lines[Branch[r]->line], bReversed[r]);
				ConnLen[r] = Road[r].Length();
				// Carry on along the trunk that follows, so the turnout can reach past the node.
				for (int32 li = 0; li < int32(Geometry.lines.size()); ++li)
				{
					const wb::present::CentreLine& Line = Geometry.lines[size_t(li)];
					if (Line.kind != wb::present::LineKind::Trunk || Line.closed || Line.samples.size() < 2) { continue; }
					const FVector End = Road[r].P.Last();
					const wb::present::RailSample& F = Line.samples.front();
					const wb::present::RailSample& L = Line.samples.back();
					const bool bAtStart = FVector::DistSquared(End, FVector(F.pos.x, F.pos.y, F.pos.z)) < 0.01;
					const bool bAtEnd = FVector::DistSquared(End, FVector(L.pos.x, L.pos.y, L.pos.z)) < 0.01;
					if (!bAtStart && !bAtEnd) { continue; }
					const FVector LineDir = bAtStart ? FVector(F.tangent.x, F.tangent.y, F.tangent.z) : -FVector(L.tangent.x, L.tangent.y, L.tangent.z);
					if (FVector::DotProduct(LineDir, Road[r].T.Last()) < 0.9) { continue; }
					Road[r].Append(Line, bAtEnd);
					Attached[r] = li;
					bAttachedAtStart[r] = bAtStart;
					break;
				}
			}
			// The turnout ends where the two roads are far enough apart for each to have its own sleepers.
			const double Clear = 3.3;
			double Reach[2] = { ConnLen[0], ConnLen[1] };
			for (int32 r = 0; r < 2; ++r)
			{
				const FWbRailCurve& Other = Road[1 - r];
				double D = 1.0;
				for (; D < Road[r].Length() - 0.01; D += 0.25)
				{
					FVector Pos, Tan;
					double Bank = 0.0;
					Road[r].At(D, Pos, Tan, Bank);
					if (FMath::Abs(Other.Offset(Pos)) >= Clear) { break; }
				}
				// Whole sleeper spacings from the toe end, so the plain line beyond starts cleanly.
				Reach[r] = FMath::Min(Road[r].Length(), FMath::CeilToDouble(D / SleeperPitch) * SleeperPitch);
				// Never less than the connection itself: nothing else draws what is left of it.
				Reach[r] = FMath::Max(Reach[r], ConnLen[r]);
				if (Attached[r] >= 0)
				{
					FVector2D& Tr = Trim.FindOrAdd(Attached[r], FVector2D::ZeroVector);
					const double Take = FMath::Max(0.0, Reach[r] - ConnLen[r]);
					if (bAttachedAtStart[r]) { Tr.X = FMath::Max(Tr.X, Take); } else { Tr.Y = FMath::Max(Tr.Y, Take); }
				}
				else
				{
					Reach[r] = FMath::Min(Reach[r], ConnLen[r]);
				}
			}
			const uint32 Seed = Hash(uint32(Junction.hx * 73856093), uint32(Junction.hy * 19349663) + uint32(a * 7 + b));
			// Which side the second road leaves on: + = right of the first.
			FVector PosS, TanS;
			double BankS = 0.0;
			Road[1].At(Reach[1], PosS, TanS, BankS);
			const double SideSign = Road[0].Offset(PosS) >= 0.0 ? 1.0 : -1.0;
			const bool bDivergesRight = SideSign > 0.0;
			const bool bOuter0Left = bDivergesRight;      // road 0's outer rail is away from the divergence

			// 1. The bed under both roads. track_bed_2m is shaped round the sleepers of a plain panel; under a
			// turnout the timbers lie elsewhere, so it is sunk a little or its high spots bury them.
			const auto Lowered = [](const FWbRailCurve& In)
			{
				FWbRailCurve Out = In;
				for (FVector& P : Out.P) { P.Z -= 0.04; }
				return Out;
			};
			LayAlong(Lowered(Road[0]), 0.0, Reach[0], Bed, false, 2.0, Seed);
			LayAlong(Lowered(Road[1]), 0.0, Reach[1], Bed, false, 2.0, Seed + 1);

			// Where the inner rails' gauge faces cross: the nose of the common crossing.
			double Nose[2] = { Reach[0], Reach[1] };
			bool bHaveNose = false;
			for (double D = 0.5; D < Reach[1]; D += 0.02)
			{
				const FWbRailFrame F = Road[1].FrameAt(D);
				const FVector Face = F.O + F.X * (-SideSign * GaugeHalf);   // road 1's inner gauge face
				double Along = 0.0;
				const double Off = Road[0].Offset(Face, &Along) * SideSign;   // toward the diverging side is +
				if (Off >= GaugeHalf) { Nose[1] = D; Nose[0] = Along; bHaveNose = true; break; }
			}
			const double Toe = SleeperPitch;          // midway between the first two timbers
			const double Heel = Toe + 3.0;
			// How much of the inner rails the crossing replaces: the 26 degree one is 1.00 m behind its nose and 1.20 m ahead.
			const double FrogBack = bHaveFrog26 ? 1.0 : 1.3, FrogAhead = bHaveFrog26 ? 1.2 : 1.6;

			// 2. Rails. The outer (stock) rails run through; the inner rails run from the heel of the blades
			// to the wing rails of the crossing and on from the ends of its vee.
			// track_rail_bare_2m is the right-hand rail; mirrored it is the left.
			LayAlong(Road[0], 0.0, Reach[0], RailBare, bOuter0Left, 2.0, Seed + 2);
			LayAlong(Road[1], 0.0, Reach[1], RailBare, !bOuter0Left, 2.0, Seed + 3);
			if (bHaveNose)
			{
				LayAlong(Road[0], Heel, Nose[0] - FrogBack, RailBare, !bOuter0Left, 2.0, Seed + 4);
				LayAlong(Road[0], Nose[0] + FrogAhead, Reach[0], RailBare, !bOuter0Left, 2.0, Seed + 5);
				LayAlong(Road[1], Heel, Nose[1] - FrogBack, RailBare, bOuter0Left, 2.0, Seed + 6);
				LayAlong(Road[1], Nose[1] + FrogAhead, Reach[1], RailBare, bOuter0Left, 2.0, Seed + 7);
			}

			// 3. Timbers at the sleeper rhythm, one across both roads while they are close, then one each;
			// a chair under every rail on every timber (the blades and the crossing bring their own).
			const auto ChairOn = [&](const FVector& Pos, const FVector& Tan, bool bLeft, uint32 Hc)
			{
				const FWbRailFrame F = FWbRailFrame::Along(Pos, Tan, FVector::UpVector);
				AddRigid(Chair, F.Child(FVector(bLeft ? -ChairX : ChairX, 0, 0)), bLeft, Hc);
			};
			const double Last = FMath::Max(Reach[0], Reach[1]);
			for (double D = SleeperPitch * 0.5; D < Last - 0.05; D += SleeperPitch)
			{
				const uint32 H = Hash(Seed, uint32(D * 64.0));
				FVector P0, T0, P1, T1;
				double Bk = 0.0;
				Road[0].At(D, P0, T0, Bk);
				// The point of road 1 abreast of this timber.
				double D1 = D;
				for (int32 It = 0; It < 5; ++It)
				{
					Road[1].At(D1, P1, T1, Bk);
					D1 -= FVector::DotProduct(P1 - P0, T0);
				}
				Road[1].At(D1, P1, T1, Bk);
				const bool bOn0 = D < Reach[0] - 0.05;
				const bool bOn1 = D1 > 0.0 && D1 < Reach[1] - 0.05;
				const double Apart = FVector::Dist2D(P0, P1);
				if (bOn0 && bOn1 && Apart < Clear + 0.2)
				{
					// One timber under both roads, as long as it must be (a real turnout's last timbers are 5 m and more).
					const double Need = Apart + 2.0 * (ChairX + 0.55);
					AddRigid(Timber, FWbRailFrame::Along(0.5 * (P0 + P1), (T0 + T1).GetSafeNormal(), FVector::UpVector), false, H, FVector(FMath::Clamp(Need / 4.2, 0.72, 1.5), 1.0, 1.0));
				}
				else
				{
					if (bOn0) { AddRigid(Timber, FWbRailFrame::Along(P0, T0, FVector::UpVector), false, H, FVector(0.66, 1.0, 1.0)); }
					if (bOn1) { AddRigid(Timber, FWbRailFrame::Along(P1, T1, FVector::UpVector), false, H + 1, FVector(0.66, 1.0, 1.0)); }
				}
				if (bOn0) { ChairOn(P0, T0, bOuter0Left, H + 2); }
				if (bOn1) { ChairOn(P1, T1, !bOuter0Left, H + 3); }
				if (D > Heel && bHaveNose)
				{
					const bool bFrog0 = D > Nose[0] - FrogBack - 0.15 && D < Nose[0] + FrogAhead + 0.15;
					const bool bFrog1 = D1 > Nose[1] - FrogBack - 0.15 && D1 < Nose[1] + FrogAhead + 0.15;
					if (bOn0 && !bFrog0) { ChairOn(P0, T0, !bOuter0Left, H + 4); }
					if (bOn1 && !bFrog1) { ChairOn(P1, T1, bOuter0Left, H + 5); }
				}
			}

			// 4. The blades, set for the straighter road, their toe midway between two timbers. The mesh has its
			// left blade closed, which sets a left-hand turnout for the straight road; mirrored for a right-hand one.
			const FWbRailFrame ToeFrame = Road[0].FrameAt(Toe);
			AddRigid(Blades, ToeFrame, bDivergesRight, Seed + 20);
			{
				FTurnout Turnout;
				Turnout.Toe = ToeFrame.O;
				Turnout.Dir = ToeFrame.Y;
				Turnout.bDivergesRight = bDivergesRight;
				// The stem: the plain line that ends where this turnout begins.
				for (const wb::present::CentreLine& Line : Geometry.lines)
				{
					if (Line.kind != wb::present::LineKind::Trunk || Line.samples.size() < 2) { continue; }
					const wb::present::RailSample& F = Line.samples.front();
					const wb::present::RailSample& L = Line.samples.back();
					const bool bTouches = FVector::DistSquared(Road[0].P[0], FVector(F.pos.x, F.pos.y, F.pos.z)) < 0.01 || FVector::DistSquared(Road[0].P[0], FVector(L.pos.x, L.pos.y, L.pos.z)) < 0.01;
					if (bTouches && L.dist >= 200.0) { Turnout.bMainLine = true; }
				}
				Turnouts.Add(Turnout);
			}
			// 5. The common crossing, on the bisector of the two roads at the nose.
			if (bHaveNose)
			{
				const FWbRailFrame F0 = Road[0].FrameAt(Nose[0]);
				const FWbRailFrame F1 = Road[1].FrameAt(Nose[1]);
				const FVector NosePos = F0.O + F0.X * (SideSign * GaugeHalf);
				AddRigid(bHaveFrog26 ? Frog26 : Frog, FWbRailFrame::Along(NosePos, (F0.Y + F1.Y).GetSafeNormal(), FVector::UpVector), false, Seed + 21);
				// 6. A check rail opposite the nose on each outer rail. The mesh sits inside a left-hand rail.
				LayAlong(Road[0], Nose[0] - 1.0, Nose[0] + 1.0, CheckRail, !bOuter0Left, 2.0, Seed + 22);
				LayAlong(Road[1], Nose[1] - 1.0, Nose[1] + 1.0, CheckRail, bOuter0Left, 2.0, Seed + 23);
			}
			Stats.Metres += Reach[0] + Reach[1];
			++Stats.Junctions;
		}
	}
	(void)Map;
}

// ---- The whole map --------------------------------------------------------------------------

void FWbRailTrack::Build(AActor* Owner, const wb::Map& Map, const wb::present::TrackGeometry& Geometry, const TArray<FIntPoint>* RailTiles)
{
	const double T0 = FPlatformTime::Seconds();
	for (const TWeakObjectPtr<USplineMeshComponent>& C : SplineParts) { if (C.IsValid()) { C->DestroyComponent(); } }
	SplineParts.Reset();
	BuildOwner = Owner;
	Technique = FMath::RoundToInt32(FWbTune::Get().F(TEXT("rail.technique"), 0.0f));
	Batches.Reset();
	DeadEnds.Reset();
	Turnouts.Reset();
	Tunnels.Reset();
	Stats = FStats();
	for (const wb::present::StructureRun& Run : Geometry.structures) { if (Run.layer == wb::kLayerTunnel) { Tunnels.Add(Run); } }
	bHaveSidingPanel = WbRail::FindMesh(PanelSiding) != nullptr;
	bHaveFrog26 = WbRail::FindMesh(Frog26) != nullptr;

	// Turnouts first: they say how much of each neighbouring trunk they take over.
	TMap<int32, FVector2D> Trim;
	const bool bDressJunctions = FWbTune::Get().F(TEXT("rail.junction_parts"), 1.0f) > 0.5f;
	TSet<int32> InJunction;
	if (bDressJunctions)
	{
		for (const wb::present::Junction& Junction : Geometry.junctions)
		{
			const int32 Before = Stats.Junctions;
			BuildJunction(Map, Geometry, Junction, Trim);
			if (Stats.Junctions > Before)
			{
				for (const wb::present::JunctionBranch& B : Junction.branches) { if (B.line != 0xFFFFFFFFu) { InJunction.Add(int32(B.line)); } }
			}
		}
	}

	TArray<FVector> ConnEnds;
	for (const wb::present::CentreLine& Line : Geometry.lines)
	{
		if (Line.kind == wb::present::LineKind::Connection && Line.samples.size() >= 2)
		{
			ConnEnds.Add(FVector(Line.samples.front().pos.x, Line.samples.front().pos.y, Line.samples.front().pos.z));
			ConnEnds.Add(FVector(Line.samples.back().pos.x, Line.samples.back().pos.y, Line.samples.back().pos.z));
		}
	}
	for (int32 li = 0; li < int32(Geometry.lines.size()); ++li)
	{
		const wb::present::CentreLine& Line = Geometry.lines[size_t(li)];
		if (Line.samples.size() < 2 || InJunction.Contains(li)) { continue; }
		FWbRailCurve Curve;
		Curve.Append(Line);
		const FVector2D* Tr = Trim.Find(li);
		const double From = Tr ? FMath::Max(Tr->X, 0.0) : 0.0;
		const double To = Curve.Length() - (Tr ? FMath::Max(Tr->Y, 0.0) : 0.0);
		bSidingLine = false;
		if (Line.kind == wb::present::LineKind::Trunk && !Line.closed)
		{
			// An end that no connection touches is the end of the line: it gets a buffer stop, and the line is a siding.
			for (int32 End = 0; End < 2; ++End)
			{
				const FVector Pos = End == 0 ? Curve.P[0] : Curve.P.Last();
				bool bJoined = false;
				for (const FVector& C : ConnEnds) { if (FVector::DistSquared(C, Pos) < 0.04) { bJoined = true; break; } }
				const bool bGuide = Curve.Layer.Num() > 0 && Curve.Layer[0] == wb::kLayerGuide;   // rail (the decades): no buffer stop up on a guideway
				if (!bJoined && !bGuide) { DeadEnds.Add({ Pos, End == 0 ? -Curve.T[0] : Curve.T.Last() }); bSidingLine = true; }
			}
		}
		BuildPlain(Curve, From, To, Map, Hash(uint32(Line.id), uint32(Line.id >> 32)));
		++Stats.Lines;
	}
	// rail (the decades): the elevated guideway's pylons (docs/core/api.md 17.8): the pylon hangs from the running surface
	// (its shaft runs down into the ground), its foot stands on the ground, ivy climbs one in four of the taller ones.
	// rail (the decades): the Swift's station on a guide-layer platform run (docs/art/asset-contract.md, the 2045 maglev
	// station): an end at each end (turned outward), the entry module (stairs, escalators, lifts, ticket hall) in the middle
	// and bays between, along the run at its running surface; the guideway's beams run through it. A run beside one
	// already laid (a second platform of the same station) is left to that one's roof: the kit is a whole station 32 m wide.
	{
		static const FName StBay(TEXT("station_2045_maglev_a")), StEntry(TEXT("station_2045_maglev_entry_a")), StEnd(TEXT("station_2045_maglev_end_a"));
		if (WbRail::FindMesh(StBay) && WbRail::FindMesh(StEnd))
		{
			const auto GuideStation = [&Map](int32 X, int32 Y) { return Map.has_tile(X, Y) && Map.tile(X, Y).station != 0 && wb::platform_layer(Map.tile(X, Y)) == wb::kLayerGuide; };
			TSet<FIntPoint> Laid;
			// perf-cpu: only the rail tiles when the caller has them (all 16.7 million of the region: 50 ms a change)
			TArray<FIntPoint> All;
			if (!RailTiles) { All.Reserve(Map.width() * Map.height()); for (int32 Y = 0; Y < Map.height(); ++Y) { for (int32 X = 0; X < Map.width(); ++X) { All.Add(FIntPoint(X, Y)); } } }
			for (const FIntPoint& XY : RailTiles ? *RailTiles : All)
			{
				const int32 X = XY.X, Y = XY.Y;
				{
					if (!GuideStation(X, Y) || Laid.Contains(FIntPoint(X, Y))) { continue; }
					const bool bEW = GuideStation(X + 1, Y) || !GuideStation(X, Y + 1);
					const FIntPoint Step = bEW ? FIntPoint(1, 0) : FIntPoint(0, 1), Side = bEW ? FIntPoint(0, 1) : FIntPoint(1, 0);
					int32 N = 0;
					bool bBeside = false;
					while (GuideStation(X + Step.X * N, Y + Step.Y * N))
					{
						const FIntPoint T(X + Step.X * N, Y + Step.Y * N);
						bBeside |= Laid.Contains(T - Side) || Laid.Contains(T + Side);
						Laid.Add(T);
						++N;
					}
					if (bBeside || N < 3) { continue; }
					const wb::Tile& First = Map.tile(X, Y);
					const double Z = First.guide_level + wb::present::kRailTopM;
					const FVector Dir(Step.X, Step.Y, 0.0);
					const FVector Start((X + 0.5) * 8.0 - Step.X * 4.0, (Y + 0.5) * 8.0 - Step.Y * 4.0, Z);
					const double Length = N * 8.0;
					const double Middle = Length - 16.0;   // between the ends
					const bool bEntry = WbRail::FindMesh(StEntry) != nullptr && Middle >= 32.0;
					const int32 Bays = FMath::Max(0, FMath::RoundToInt32((Middle - (bEntry ? 32.0 : 0.0)) / 16.0));
					const double Stretch = (Middle - (bEntry ? 32.0 : 0.0)) / FMath::Max(Bays * 16.0, 1.0);
					const uint32 Seed = Hash(PlaceKey(Start), 21u);
					// The ends: origin on the joint with the last bay, +Y outward.
					AddRigid(StEnd, FWbRailFrame::Along(Start + Dir * 8.0, -Dir, FVector::UpVector), false, Seed);
					AddRigid(StEnd, FWbRailFrame::Along(Start + Dir * (Length - 8.0), Dir, FVector::UpVector), false, Hash(Seed, 1u));
					double At = 8.0;
					const int32 Before = Bays / 2;
					for (int32 B = 0; B < Bays + (bEntry ? 1 : 0); ++B)
					{
						const bool bIsEntry = bEntry && B == Before;
						const double Len = bIsEntry ? 32.0 : 16.0 * Stretch;
						AddRigid(bIsEntry ? StEntry : StBay, FWbRailFrame::Along(Start + Dir * (At + Len * 0.5), Dir, FVector::UpVector), false, Hash(Seed, 2u + B), FVector(1.0, bIsEntry ? 1.0 : Stretch, 1.0));
						At += Len;
					}
				}
			}
		}
	}
	const bool bSwift = IsSwiftYear(Year) && WbRail::FindMesh(SwiftPylon) != nullptr;
	// rail (the decades): the Swift's tall pylon (any height up to 30 m) and its lineside cantilever (a foot at a road's
	// verge or beside track), placed by the running surface and buried, never stretched (docs/art/asset-contract.md,
	// "Pylons over houses and beside the railway").
	static const FName SwiftTall(TEXT("guideway_2045_pylon_tall")), SwiftTallFoot(TEXT("guideway_2045_pylon_tall_foot"));
	static const FName SwiftSide(TEXT("guideway_2045_pylon_lineside")), SwiftSideFoot(TEXT("guideway_2045_pylon_lineside_foot"));
	const bool bSwiftTall = bSwift && WbRail::FindMesh(SwiftTall) != nullptr, bSwiftSide = bSwift && WbRail::FindMesh(SwiftSide) != nullptr;
	const double TallFromM = FWbTune::Get().F(TEXT("rail.swift_tall_from_m"), 18.0f);
	for (const wb::present::GuidePylon& Py : Geometry.pylons)
	{
		const FVector Top(Py.top.x, Py.top.y, Py.top.z + wb::present::kRailTopM);
		const FVector Dir(FMath::Cos(Py.yaw), FMath::Sin(Py.yaw), 0.0);
		const uint32 Seed = Hash(PlaceKey(Top), 12u);
		const bool bLineside = Py.on_road || Py.on_track;   // a foot at a road's verge or beside track (docs/core/api.md 17.8)
		if (bSwiftSide && bLineside)
		{
			// The cantilever: its origin over the beam's axis, its shaft 3.4 m to +X, turned about Z to the foot's side.
			FWbRailFrame Head = FWbRailFrame::Along(Top, Dir, FVector::UpVector);
			const FVector Across(Py.foot_x - Top.X, Py.foot_y - Top.Y, 0.0);
			const bool bTurn = FVector::DotProduct(Head.X, Across) < 0.0;
			if (bTurn) { Head = Head.AboutZ(UE_DOUBLE_PI); }
			AddRigid(SwiftSide, Head, false, Seed);
			FWbRailFrame Foot = FWbRailFrame::Along(FVector(Py.foot_x, Py.foot_y, Py.ground), Dir, FVector::UpVector);
			if (bTurn) { Foot = Foot.AboutZ(UE_DOUBLE_PI); }
			AddRigid(WbRail::FindMesh(SwiftSideFoot) ? SwiftSideFoot : SwiftFoot, Foot, false, Hash(Seed, 13u));
			continue;
		}
		if (bSwiftTall && Top.Z - Py.ground > TallFromM)
		{
			AddRigid(SwiftTall, FWbRailFrame::Along(Top, Dir, FVector::UpVector), false, Seed);
			AddRigid(WbRail::FindMesh(SwiftTallFoot) ? SwiftTallFoot : SwiftFoot, FWbRailFrame::Along(FVector(Top.X, Top.Y, Py.ground), Dir, FVector::UpVector), false, Hash(Seed, 13u));
			continue;
		}
		// On a road the pylon stands at the verge (the core's foot) and its head reaches across to the beam: the shaft at
		// the foot, and (until the kit has a reaching head) a plain arm from its head to under the beam.
		const FVector Shaft = Py.on_road ? FVector(Py.foot_x, Py.foot_y, Top.Z) : Top;
		AddRigid(bSwift ? SwiftPylon : GuidewayPylon, FWbRailFrame::Along(Shaft, Dir, FVector::UpVector), false, Seed);
		const FWbRailFrame Foot = FWbRailFrame::Along(FVector(Shaft.X, Shaft.Y, Py.ground), Dir, FVector::UpVector);
		AddRigid(bSwift ? SwiftFoot : GuidewayFoot, Foot, false, Hash(Seed, 13u));
		if (!bSwift && Py.top.z - Py.ground >= 7.5 && (Hash(Seed, 14u) & 3u) == 0u) { AddRigid(GuidewayIvy, Foot, false, Hash(Seed, 15u)); }
		if (Py.on_road)
		{
			const FVector Across = FVector(Top.X - Shaft.X, Top.Y - Shaft.Y, 0.0);
			const double Reach = Across.Size();
			if (Reach > 0.3)
			{
				const FVector Mid = (Shaft + Top) * 0.5 - FVector(0.0, 0.0, 2.6);
				AddRigid(StandInBox, FWbRailFrame::Along(Mid, Across / Reach, FVector::UpVector), false, Hash(Seed, 16u), FVector(1.2, Reach + 1.2, 1.0));
			}
		}
	}
	{ WB_SCOPE(TrackFlush); Flush(Owner); }
	Stats.BuildMs = (FPlatformTime::Seconds() - T0) * 1000.0;
}

void FWbRailTrack::Flush(AActor* Owner)
{
	Chunks.ChunkM = FMath::Max(double(FWbTune::Get().F(TEXT("rail.chunk_m"), 128.0f)), 16.0);
	Chunks.Commit(Owner, Batches, CustomFloats);
	Stats.Instances = Chunks.GetStats().Instances;
	Stats.Components = Chunks.GetStats().Components;
	Stats.Changed = Chunks.GetStats().Changed;
	Batches.Reset();
}
