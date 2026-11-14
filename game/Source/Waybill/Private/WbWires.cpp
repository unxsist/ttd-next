#include "WbWires.h"
#include "WbCommon.h"
#include "WbRailAssets.h"

#include "wb/map.h"
#include "wb/present/track_geom.h"
#include "wb/track.h"

namespace
{
	const FName Box(TEXT("stand_in_box"));   // until the overhead line kit is imported
	constexpr double MastSide = 2.8;          // metres from the track's centre to the mast
	constexpr double ContactZ = 5.5;          // contact wire over the rail top
	constexpr double MessengerZ = 1.2;        // messenger wire over the contact wire
	constexpr double Stagger = 0.2;           // the zigzag that spreads the pantograph's wear

	FVector V3(const wb::present::Vec3& V) { return FVector(V.x, V.y, V.z); }

	/** A thin box from A to B (rail space), Thick metres square. */
	void Bar(TMap<FName, FWbRailBatch>& Out, const FVector& A, const FVector& B, double Thick)
	{
		const FVector D = B - A;
		const double Len = D.Size();
		if (Len < 0.01) { return; }
		const FVector Dir = D / Len;
		const FVector Up = FMath::Abs(Dir.Z) > 0.9 ? FVector(1, 0, 0) : FVector::UpVector;
		FTransform Xf = FWbRailFrame::Along((A + B) * 0.5, Dir, Up).ToUE();
		Xf.SetScale3D(FVector(Thick, Len, Thick));
		Out.FindOrAdd(Box).Transforms.Add(Xf);
	}
}

void FWbWires::Build(AActor* Owner, const wb::Map& Map, const wb::present::TrackGeometry& Geometry)
{
	TMap<FName, FWbRailBatch> Out;
	Masts = 0;
	Wired = 0.0;
	// rail (the decades): the feet of the guideway's lineside pylons beside track (GuidePylon::on_track, 3.4 m out): a
	// mast on that side would stand in one (docs/art/asset-contract.md), so it goes to the track's other side there.
	TArray<FVector2D> PylonFeet;
	for (const wb::present::GuidePylon& Py : Geometry.pylons) { if (Py.on_track) { PylonFeet.Add(FVector2D(Py.foot_x, Py.foot_y)); } }
	const auto NearPylon = [&PylonFeet](const FVector& At)
	{
		for (const FVector2D& F : PylonFeet) { if (FVector2D::DistSquared(F, FVector2D(At.X, At.Y)) < 6.0 * 6.0) { return true; } }
		return false;
	};
	int32 Moved = 0;
	const auto KindOf = [&Map](const wb::present::RailSample& S) -> uint8
	{
		const wb::u32 Tile = wb::ref_tile(S.piece);
		if (Tile >= Map.tile_count()) { return wb::kRailPlain; }
		return wb::rail_of(Map.tile_at(Tile), S.layer);
	};
	for (const wb::present::CentreLine& Line : Geometry.lines)
	{
		const std::vector<wb::present::RailSample>& Samples = Line.samples;
		if (Samples.size() < 2) { continue; }
		// The wired stretches of the line, one after the other.
		size_t I = 0;
		while (I < Samples.size())
		{
			const uint8 K = KindOf(Samples[I]);
			if (K != wb::kRailElectric && K != wb::kRailHighSpeed) { ++I; continue; }
			size_t J = I;
			while (J + 1 < Samples.size() && (KindOf(Samples[J + 1]) == wb::kRailElectric || KindOf(Samples[J + 1]) == wb::kRailHighSpeed)) { ++J; }
			// Masts along it: 45 m apart on the straight, closer where the line bends (the chord must stay over the rails).
			TArray<FVector> Wire, Side;
			TArray<bool> InTunnel;
			double Next = Samples[I].dist;
			for (size_t S = I; S <= J; ++S)
			{
				if (Samples[S].dist + 1e-6 < Next && S != J) { continue; }
				const wb::present::RailSample& P = Samples[S];
				const FVector Pos = V3(P.pos), Tan = V3(P.tangent).GetSafeNormal2D();
				const FVector Right(Tan.Y, -Tan.X, 0.0);
				// How much it bends over the next 20 m sets the span.
				size_t Ahead = S;
				while (Ahead < J && Samples[Ahead].dist < P.dist + 20.0) { ++Ahead; }
				const double Turn = FMath::Acos(FMath::Clamp(FVector::DotProduct(Tan, V3(Samples[Ahead].tangent).GetSafeNormal2D()), -1.0, 1.0));
				const double Span = Turn > FMath::DegreesToRadians(6.0) ? 25.0 : Turn > FMath::DegreesToRadians(2.0) ? 35.0 : 45.0;
				Next = P.dist + Span;
				const bool bTunnel = P.layer == wb::kLayerTunnel;
				const double Zig = (Wire.Num() & 1) ? Stagger : -Stagger;
				Wire.Add(Pos + Right * Zig + FVector(0, 0, wb::present::kRailTopM + ContactZ));
				Side.Add(Right);
				InTunnel.Add(bTunnel);
				if (!bTunnel)
				{
					// The mast beside the track and its arm out over the wires (on the far side from a guideway pylon's foot).
					FVector Foot = Pos + Right * MastSide;
					if (NearPylon(Foot)) { Foot = Pos - Right * MastSide; ++Moved; }
					Bar(Out, Foot - FVector(0, 0, 0.5), Foot + FVector(0, 0, wb::present::kRailTopM + ContactZ + MessengerZ + 0.6), 0.28);
					Bar(Out, Foot + FVector(0, 0, wb::present::kRailTopM + ContactZ + MessengerZ + 0.3), Wire.Last() + FVector(0, 0, MessengerZ), 0.08);
					Bar(Out, Foot + FVector(0, 0, wb::present::kRailTopM + ContactZ - 0.2), Wire.Last(), 0.06);
					++Masts;
				}
			}
			for (int32 W = 0; W + 1 < Wire.Num(); ++W)
			{
				Bar(Out, Wire[W], Wire[W + 1], 0.022);
				Bar(Out, Wire[W] + FVector(0, 0, MessengerZ), Wire[W + 1] + FVector(0, 0, MessengerZ), 0.02);
			}
			Wired += Samples[J].dist - Samples[I].dist;
			I = J + 1;
		}
	}
	Chunks.Commit(Owner, Out, 0);
	UE_LOG(LogWb, Display, TEXT("LogWb: rail: overhead wires: %.0f m wired, %d masts (stand-ins until the overhead line kit), %d moved across from a guideway pylon"), Wired, Masts, Moved);
}
