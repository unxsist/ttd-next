#include "WbRailSite.h"

#include "WbAssets.h"
#include "WbMapData.h"
#include "WbObjects.h"
#include "WbRailTrack.h"
#include "WbRailWeir.h"
#include "WbTerrain.h"
#include "WbTune.h"
#include "WbWeather.h"

#include "Algo/BinarySearch.h"
#include "Algo/Reverse.h"

#include "wb/track.h"

namespace
{
	const FVector Up(0, 0, 1);

	// ---- The loading gauge ------------------------------------------------------------------
	// Half the width a vehicle may fill, with the room it needs to pass: the coaches are 2.69 m wide
	// and a platform face stands 1.55 m from the centre line.
	constexpr double GaugeHalfWidth = 1.50;
	// From just above the rails (0.45 m) to above the tallest chimney, measured from the track's base.
	constexpr double GaugeBottom = 0.50, GaugeTop = 4.45;
	// The vehicle whose sweep sets the gauge on a curve: the longest coach, riding on its bogie pivots.
	constexpr double VehicleLength = 13.52, VehiclePivots = 8.4;

	// ---- What a thing is made of, for the checks --------------------------------------------
	struct FShape
	{
		TArray<FBox> Solids;     // asset space, metres
		TArray<FBox> Openings;   // where a track may pass through the solids
		bool bIgnore = false;    // part of the track itself
	};

	FBox BoxOf(double X0, double X1, double Y0, double Y1, double Z0, double Z1)
	{
		return FBox(FVector(X0, Y0, Z0), FVector(X1, Y1, Z1));
	}

	/** A part's box, turned to its rest angle about its axis and moved to its pivot. */
	FBox PartBox(const FWbRailPartDef& Part)
	{
		const FWbRailAssetDef& Def = WbRail::Asset(Part.Mesh);
		if (!Def.bValid || !Def.Bounds.IsValid) { return FBox(ForceInit); }
		const FQuat Turn(Part.Axis.GetSafeNormal(), FMath::DegreesToRadians(Part.RestDeg));
		FBox Out(ForceInit);
		for (int32 k = 0; k < 8; ++k)
		{
			const FVector Corner((k & 1) ? Def.Bounds.Max.X : Def.Bounds.Min.X, (k & 2) ? Def.Bounds.Max.Y : Def.Bounds.Min.Y, (k & 4) ? Def.Bounds.Max.Z : Def.Bounds.Min.Z);
			Out += Part.At + Turn.RotateVector(Corner);
		}
		return Out;
	}

	const FShape& ShapeOf(FName Asset)
	{
		static TMap<FName, FShape> Cache;
		if (const FShape* Found = Cache.Find(Asset)) { return *Found; }
		FShape Shape;
		const FString Id = Asset.ToString();
		// The track's own furniture lies in the gauge by design.
		Shape.bIgnore = Id.StartsWith(TEXT("track_")) || Id == TEXT("prop_rail_crossing_deck") || Id == TEXT("prop_rail_buffer_stop");
		const FWbRailAssetDef& Def = WbRail::Asset(Asset);
		if (Def.bValid && Def.Bounds.IsValid)
		{
			Shape.Solids.Add(Def.Bounds);
			for (const FWbRailPartDef& Part : Def.Parts)
			{
				if (Part.Kind != EWbRailPart::Rotor) { continue; }
				const FBox Box = PartBox(Part);
				if (Box.IsValid) { Shape.Solids.Add(Box); }
			}
		}
		const double Far = 1e4;
		const FWbAssetInfo* Info = FWbAssets::Get().Find(Asset);
		const TSharedPtr<FJsonObject> Json = Info ? Info->Sidecar : nullptr;
		const TSharedPtr<FJsonObject>* Obj = nullptr;
		// A bridge piece whose origin is at the deck (a span, an abutment): the track runs on it, between the
		// parapets or the girders (the contract: 4.4 m clear). Piers, shafts and bases leave no way through.
		bool bDeck = Id == TEXT("viaduct_arch_8m") || Id == TEXT("viaduct_abutment");
		if (Json.IsValid() && Json->TryGetObjectField(TEXT("bridge_kit"), Obj))
		{
			FString Role;
			(*Obj)->TryGetStringField(TEXT("role"), Role);
			bDeck = Role == TEXT("span") || Role == TEXT("abutment");
		}
		if (bDeck)
		{
			double Clear = 4.4;
			if (Json.IsValid() && Json->TryGetObjectField(TEXT("dims"), Obj)) { (*Obj)->TryGetNumberField(TEXT("clear_between_parapets"), Clear); }
			// From 0.75 m below the deck's line: track may leave a bridge on a gradient of a level a tile, which
			// over an abutment's five or six metres into the bank takes the gauge that far down.
			Shape.Openings.Add(BoxOf(-Clear * 0.5, Clear * 0.5, -Far, Far, -0.75, Far));
		}
		// A portal: its opening, as wide as it is at its narrowest, up to the crown.
		if (Json.IsValid() && Json->TryGetObjectField(TEXT("opening"), Obj))
		{
			double Width = 5.0, Crown = 6.0;
			(*Obj)->TryGetNumberField(TEXT("min_width"), Width);
			(*Obj)->TryGetNumberField(TEXT("crown_z"), Crown);
			Shape.Openings.Add(BoxOf(-Width * 0.5, Width * 0.5, -Far, Far, -1.0, Crown));
		}
		// Any asset may say where a track passes through it: "track_openings": [{"min": [x, y, z], "max": [x, y, z]}, ...].
		// An asset that lists them knows better than the defaults above: its boxes replace them.
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		const bool bOwnOpenings = Json.IsValid() && Json->TryGetArrayField(TEXT("track_openings"), List) && List->Num() > 0;
		if (bOwnOpenings)
		{
			Shape.Openings.Reset();
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				const TSharedPtr<FJsonObject>* Box = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* Min = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* Max = nullptr;
				if (Value->TryGetObject(Box) && (*Box)->TryGetArrayField(TEXT("min"), Min) && (*Box)->TryGetArrayField(TEXT("max"), Max) && Min->Num() == 3 && Max->Num() == 3)
				{
					Shape.Openings.Add(FBox(FVector((*Min)[0]->AsNumber(), (*Min)[1]->AsNumber(), (*Min)[2]->AsNumber()), FVector((*Max)[0]->AsNumber(), (*Max)[1]->AsNumber(), (*Max)[2]->AsNumber())));
				}
			}
		}
		// Until their sidecars say so (the numbers are from their notes): the footbridge spans two tracks
		// with 5.26 m under its girders between the platform faces; a track runs through the goods shed
		// under doors 3.0 m wide beside its inside platform.
		if (Shape.Openings.Num() == 0)
		{
			if (Id == TEXT("footbridge_a")) { Shape.Openings.Add(BoxOf(-5.55, 5.55, -Far, Far, -1.0, 5.26)); }
			else if (Id == TEXT("goods_shed_a")) { Shape.Openings.Add(BoxOf(-1.52, 1.55, -Far, Far, -1.0, 5.27)); }
		}
		// Until its sidecar says so (measured on the exported mesh): the low arch abutment's walls stand 4.4 m
		// apart, but the pillars that end them (y 5.35 to 6.61 into the bank) carry caps 1.2 m square that reach
		// 0.37 m in over the track from each side, 1.45 to 1.65 m above the deck: between the caps the way is
		// 3.54 m wide. Two boxes that overlap by a gauge box's length: between the walls as far as the pillars,
		// and between the caps. (Hollowbrook's express passes the south abutment's west cap with 0.1 m or less to spare.)
		if (Id == TEXT("bridge_arch_abutment") && !bOwnOpenings)
		{
			Shape.Openings.Reset();
			Shape.Openings.Add(BoxOf(-2.2, 2.2, -Far, 5.35, -0.75, Far));
			Shape.Openings.Add(BoxOf(-1.768, 1.768, 4.35, Far, -0.75, Far));
		}
		return Cache.Add(Asset, MoveTemp(Shape));
	}

	// ---- Boxes that are not square to the axes -----------------------------------------------
	struct FObb
	{
		FVector C;
		FVector A[3];
		double E[3];
	};

	FObb ObbOf(const FBox& Box, const FWbRailFrame& Frame, double Shrink)
	{
		FObb O;
		O.C = Frame.Point(Box.GetCenter());
		O.A[0] = Frame.X; O.A[1] = Frame.Y; O.A[2] = Frame.Z;
		const FVector Ext = Box.GetExtent();
		O.E[0] = FMath::Max(Ext.X - Shrink, 0.0); O.E[1] = FMath::Max(Ext.Y - Shrink, 0.0); O.E[2] = FMath::Max(Ext.Z - Shrink, 0.0);
		return O;
	}

	/** The separating axis test. */
	bool Overlap(const FObb& P, const FObb& Q)
	{
		const FVector D = Q.C - P.C;
		const auto Separated = [&](const FVector& Axis) -> bool
		{
			const double Len2 = Axis.SizeSquared();
			if (Len2 < 1e-10) { return false; }
			double Rp = 0.0, Rq = 0.0;
			for (int32 i = 0; i < 3; ++i)
			{
				Rp += P.E[i] * FMath::Abs(FVector::DotProduct(P.A[i], Axis));
				Rq += Q.E[i] * FMath::Abs(FVector::DotProduct(Q.A[i], Axis));
			}
			return FMath::Abs(FVector::DotProduct(D, Axis)) > Rp + Rq;
		};
		for (int32 i = 0; i < 3; ++i) { if (Separated(P.A[i]) || Separated(Q.A[i])) { return false; } }
		for (int32 i = 0; i < 3; ++i) { for (int32 j = 0; j < 3; ++j) { if (Separated(FVector::CrossProduct(P.A[i], Q.A[j]))) { return false; } } }
		return true;
	}

	FBox MapBoxOf(const FBox& Box, const FWbRailFrame& Frame)
	{
		FBox Out(ForceInit);
		for (int32 k = 0; k < 8; ++k)
		{
			Out += Frame.Point(FVector((k & 1) ? Box.Max.X : Box.Min.X, (k & 2) ? Box.Max.Y : Box.Min.Y, (k & 4) ? Box.Max.Z : Box.Min.Z));
		}
		return Out;
	}

	FVector ToAsset(const FWbRailFrame& Frame, const FVector& MapPoint)
	{
		const FVector D = MapPoint - Frame.O;
		return FVector(FVector::DotProduct(D, Frame.X), FVector::DotProduct(D, Frame.Y), FVector::DotProduct(D, Frame.Z));
	}

	int64 TileKey(int32 X, int32 Y) { return (int64(X) << 32) ^ int64(uint32(Y)); }

	FString At(const FVector& P) { return FString::Printf(TEXT("(%.1f, %.1f)"), P.X, P.Y); }

	// ---- The kits ----------------------------------------------------------------------------
	double Num(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, double Default)
	{
		double V = Default;
		Obj->TryGetNumberField(Field, V);
		return V;
	}

	TArray<FWbBridgeKit> LoadKits()
	{
		TMap<FName, FWbBridgeKit> ByName;
		for (const TPair<FName, FWbAssetInfo>& Pair : FWbAssets::Get().All())
		{
			const FWbAssetInfo& Info = Pair.Value;
			const TSharedPtr<FJsonObject>* KitObj = nullptr;
			if (!Info.Sidecar.IsValid() || !Info.Sidecar->TryGetObjectField(TEXT("bridge_kit"), KitObj)) { continue; }
			const TSharedPtr<FJsonObject>& J = *KitObj;
			FString KitName, Role;
			if (!J->TryGetStringField(TEXT("kit"), KitName) || !J->TryGetStringField(TEXT("role"), Role)) { continue; }
			FWbBridgeKit& Kit = ByName.FindOrAdd(FName(*KitName));
			Kit.Name = FName(*KitName);
			// The kit-wide numbers are repeated on every piece.
			const TArray<TSharedPtr<FJsonValue>>* Range = nullptr;
			if (J->TryGetArrayField(TEXT("clearance_m"), Range) && Range->Num() == 2)
			{
				double V = 0.0;
				if ((*Range)[0]->TryGetNumber(V)) { Kit.MinClearance = V; }
				Kit.MaxClearance = (*Range)[1]->TryGetNumber(V) ? V : 1e9;   // null: no upper limit
			}
			Kit.SpringingZ = Num(J, TEXT("springing_z"), Kit.SpringingZ);
			Kit.ShaftUnit = Num(J, TEXT("shaft_unit_m"), Kit.ShaftUnit);
			Kit.HalfWidth = FMath::Max(Kit.HalfWidth, Num(J, TEXT("half_width_m"), 0.0));
			const double Depth = Num(J, TEXT("base_depth_m"), 0.0);
			if (Role == TEXT("span"))
			{
				Kit.Spans.Add({ Info.Id, Num(J, TEXT("module_m"), 8.0) });
			}
			else if (Role == TEXT("pier")) { Kit.Pier = Info.Id; Kit.PierDepth = Depth; }
			else if (Role == TEXT("shaft"))
			{
				const TArray<TSharedPtr<FJsonValue>>* Variants = nullptr;
				if (Kit.Shafts.Num() == 0 && J->TryGetArrayField(TEXT("variants"), Variants))
				{
					for (const TSharedPtr<FJsonValue>& V : *Variants) { Kit.Shafts.Add(FName(*V->AsString())); }
				}
				Kit.Shafts.AddUnique(Info.Id);
			}
			else if (Role == TEXT("base"))
			{
				FString In = TEXT("land");
				J->TryGetStringField(TEXT("in"), In);
				(In == TEXT("water") ? Kit.BaseWater : Kit.BaseLand) = Info.Id;
				Kit.BaseTop = Num(J, TEXT("base_top_m"), Kit.BaseTop);
				Kit.BaseDepth = FMath::Max(Kit.BaseDepth, Depth);
			}
			else if (Role == TEXT("abutment")) { Kit.Abutment = Info.Id; Kit.AbutmentDepth = Depth; Kit.IntoBank = Num(J, TEXT("into_bank_m"), 5.0); }
		}
		TArray<FWbBridgeKit> Kits;
		for (TPair<FName, FWbBridgeKit>& Pair : ByName)
		{
			FWbBridgeKit& Kit = Pair.Value;
			Kit.Spans.Sort([](const FWbBridgeKit::FSpan& A, const FWbBridgeKit::FSpan& B) { return A.Module > B.Module; });
			// A variant named by a sidecar but not imported cannot be drawn.
			Kit.Shafts.RemoveAll([](FName Id) { return FWbAssets::Get().Find(Id) == nullptr; });
			if (Kit.BaseLand.IsNone()) { Kit.BaseLand = Kit.BaseWater; }
			if (Kit.BaseWater.IsNone()) { Kit.BaseWater = Kit.BaseLand; }
			if (Kit.IsUsable()) { Kits.Add(Kit); }
			else { UE_LOG(LogWb, Warning, TEXT("LogWb: sitefit: bridge kit '%s' is incomplete (spans %d, pier %s, shafts %d, base %s, abutment %s): not used"), *Kit.Name.ToString(), Kit.Spans.Num(), *Kit.Pier.ToString(), Kit.Shafts.Num(), *Kit.BaseLand.ToString(), *Kit.Abutment.ToString()); }
		}
		Kits.Sort([](const FWbBridgeKit& A, const FWbBridgeKit& B) { return A.MinClearance < B.MinClearance; });
		if (FWbAssets::Get().Find(TEXT("viaduct_arch_8m")) && FWbAssets::Get().Find(TEXT("viaduct_abutment")))
		{
			// The first viaduct's pieces, which were built for a valley 13 m deep (water at 13.1 m below the
			// deck, plinths to 12.5 m, piers to 17 m). Used only when no kit is imported; the check says so.
			FWbBridgeKit Kit;
			Kit.Name = TEXT("viaduct_retired");
			Kit.bRetired = true;
			Kit.MinClearance = 12.0;
			Kit.MaxClearance = 17.0;
			Kit.SpringingZ = -4.35;
			Kit.Spans.Add({ TEXT("viaduct_arch_8m"), 8.0 });
			Kit.PierDepth = 17.0;
			Kit.Abutment = TEXT("viaduct_abutment");
			Kit.AbutmentDepth = 17.0;
			Kit.IntoBank = 10.4;
			Kit.BaseLand = Kit.BaseWater = TEXT("viaduct_pier_base");
			Kit.HalfWidth = 4.35;
			Kits.Add(Kit);
		}
		for (const FWbBridgeKit& Kit : Kits)
		{
			UE_LOG(LogWb, Display, TEXT("LogWb: sitefit: bridge kit '%s': clearance %.1f to %s m, springing %.2f m below the deck, %d span lengths (longest %.0f m), %s"),
				*Kit.Name.ToString(), Kit.MinClearance, Kit.MaxClearance > 1e8 ? TEXT("any") : *FString::Printf(TEXT("%.1f"), Kit.MaxClearance), -Kit.SpringingZ, Kit.Spans.Num(), Kit.Spans[0].Module,
				Kit.bRetired ? TEXT("piers part of the span (retired pieces)") : Kit.ShaftUnit > 0.0 ? *FString::Printf(TEXT("piers stacked from %d shaft units on a base"), Kit.Shafts.Num()) : TEXT("one-piece piers"));
		}
		return Kits;
	}
}

// ---- The site ---------------------------------------------------------------------------------

FWbSite FWbSite::Of(const AWbTerrain* Terrain, const FVector& Origin)
{
	FWbSite Site;
	if (!Terrain) { return Site; }
	Site.Ground = [Terrain, Origin](double X, double Y) { return Terrain->HeightAt(X + Origin.X, Y + Origin.Y) - Origin.Z; };
	Site.Water = [Terrain, Origin](double X, double Y)
	{
		float SD = 0.0f, WZ = 0.0f;
		// Inside the drawn shoreline (the land's own, rounded: never the tile edge).
		if (Terrain->GetLand().Shore(X + Origin.X, Y + Origin.Y, SD, WZ) && SD < 0.0f) { return double(WZ) - Origin.Z; }
		return NoWater;
	};
	return Site;
}

// ---- Bridges ----------------------------------------------------------------------------------

const TArray<FWbBridgeKit>& WbBridge::Kits()
{
	static TArray<FWbBridgeKit> Kits = LoadKits();
	return Kits;
}

const FWbBridgeKit* WbBridge::Choose(double Clearance, bool* bOutInRange)
{
	if (bOutInRange) { *bOutInRange = false; }
	// The kits to choose from: the retired pieces only when they are all there is.
	TArray<const FWbBridgeKit*> All;
	const FWbBridgeKit* Retired = nullptr;
	for (const FWbBridgeKit& Kit : Kits()) { if (Kit.bRetired) { Retired = &Kit; } else { All.Add(&Kit); } }
	if (Retired && (All.Num() == 0 || WbSite::Before())) { All.Reset(); All.Add(Retired); }
	if (All.Num() == 0) { return nullptr; }
	for (const FWbBridgeKit* Kit : All)
	{
		if (Clearance >= Kit->MinClearance && Clearance < Kit->MaxClearance)
		{
			if (bOutInRange) { *bOutInRange = true; }
			return Kit;
		}
	}
	// Outside every range: the nearest kit still draws a bridge, and the check reports it.
	const FWbBridgeKit* Best = All[0];
	for (const FWbBridgeKit* Kit : All)
	{
		if (Clearance >= Kit->MinClearance) { Best = Kit; }
	}
	return Best;
}

FWbBridgePlan WbBridge::Plan(const wb::present::StructureRun& Run, const FWbSite& Site)
{
	FWbBridgePlan Plan;
	const bool bEW = Run.axis == wb::kAxisEW;
	const FVector Along = bEW ? FVector(1, 0, 0) : FVector(0, 1, 0);
	const FVector Across(Along.Y, -Along.X, 0.0);
	const double Level = double(Run.level);
	const FVector Start = bEW ? FVector(Run.x * 8.0, (Run.y + 0.5) * 8.0, Level) : FVector((Run.x + 0.5) * 8.0, Run.y * 8.0, Level);
	const double Length = Run.tiles * 8.0;
	const TCHAR* EndA = bEW ? TEXT("west") : TEXT("south");
	const TCHAR* EndB = bEW ? TEXT("east") : TEXT("north");
	Plan.Where = FString::Printf(TEXT("bridge at tile (%d, %d), %d tiles %s, deck at %d m"), Run.x, Run.y, Run.tiles, bEW ? TEXT("east") : TEXT("north"), Run.level);

	// Clearance: the deck over the lowest ground or water under the run, read at every joint and mid-span.
	double Lowest = TNumericLimits<double>::Max();
	for (double S = 0.0; S <= Length + 0.01; S += 4.0)
	{
		const FVector P = Start + Along * S;
		Lowest = FMath::Min(Lowest, Site.SurfaceAt(P.X, P.Y));
	}
	Plan.Clearance = Level - Lowest;
	bool bInRange = false;
	const FWbBridgeKit* Kit = Choose(Plan.Clearance, &bInRange);
	Plan.Kit = Kit;
	if (!Kit)
	{
		Plan.Problems.Add(FString::Printf(TEXT("%s: clearance %.1f m, but no bridge piece is imported: nothing stands under the deck"), *Plan.Where, Plan.Clearance));
		Plan.Summary = Plan.Where + TEXT(": no kit");
		return Plan;
	}
	if (!bInRange)
	{
		Plan.Problems.Add(FString::Printf(TEXT("%s: clearance %.1f m is outside every kit's range (drawn with '%s', made for %.1f m%s)%s"), *Plan.Where, Plan.Clearance, *Kit->Name.ToString(), Kit->MinClearance,
			Kit->MaxClearance > 1e8 ? TEXT(" and more") : *FString::Printf(TEXT(" to %.1f m"), Kit->MaxClearance),
			Plan.Clearance < Kit->MinClearance && !Kit->bRetired ? TEXT(": a run this low should be an embankment, not a bridge") : TEXT("")));
	}
	const auto AddPiece = [&](FName Id, const FWbRailFrame& Frame) { if (!Id.IsNone()) { Plan.Pieces.Add({ Id, Frame }); } };

	// ---- Spans: as many of the longest as fit, the rest with the shorter; a short one goes to the end with the higher ground.
	TArray<FWbBridgeKit::FSpan> Spans;
	double Left = Length;
	for (const FWbBridgeKit::FSpan& Span : Kit->Spans)
	{
		while (Left >= Span.Module - 0.01) { Spans.Add(Span); Left -= Span.Module; }
	}
	if (Left > 0.01)
	{
		Plan.Problems.Add(FString::Printf(TEXT("%s: kit '%s' has no span for the last %.0f m"), *Plan.Where, *Kit->Name.ToString(), Left));
	}
	if (Spans.Num() > 1 && Spans.Last().Module < Spans[0].Module - 0.01)
	{
		const FVector A = Start + Along * 4.0, B = Start + Along * (Length - 4.0);
		if (Site.GroundAt(A.X, A.Y) > Site.GroundAt(B.X, B.Y)) { Algo::Reverse(Spans); }
	}
	TArray<double> JointAt;   // metres from the start
	double Cursor = 0.0;
	for (int32 i = 0; i < Spans.Num(); ++i)
	{
		AddPiece(Spans[i].Id, FWbRailFrame::Along(Start + Along * (Cursor + Spans[i].Module * 0.5), Along, Up));
		Cursor += Spans[i].Module;
		if (i + 1 < Spans.Num()) { JointAt.Add(Cursor); }
	}

	// ---- A pier at every joint between two spans.
	int32 Floating = 0, Drowned = 0;
	for (int32 j = 0; j < JointAt.Num(); ++j)
	{
		const FVector Joint = Start + Along * JointAt[j];
		FWbBridgePlan::FJoint Info;
		Info.At = Joint;
		Info.Water = Site.WaterAt(Joint.X, Joint.Y);
		// The lowest ground under the pier's footprint: it must reach that.
		Info.Ground = Site.GroundAt(Joint.X, Joint.Y);
		for (const double Side : { -1.0, 1.0 })
		{
			const FVector P = Joint + Across * (Side * FMath::Min(Kit->HalfWidth, 2.6));
			Info.Ground = FMath::Min(Info.Ground, Site.GroundAt(P.X, P.Y));
		}
		const double Surface = FMath::Max(Site.GroundAt(Joint.X, Joint.Y), Info.Water);
		const bool bWet = Info.Water > Site.GroundAt(Joint.X, Joint.Y) + 0.05;
		Info.Top = Level + Kit->SpringingZ;
		if (Kit->bRetired)
		{
			// The pier is part of the span. Where the valley is shallow a plinth sleeve at the ground or the water line.
			Info.Foot = Level - Kit->PierDepth;
			if (Surface > Level - 12.0 && Surface < Level - 5.5)
			{
				FWbRailFrame F = FWbRailFrame::Along(Joint, Along, Up);
				F.O.Z = Surface + 1.0;
				AddPiece(Kit->BaseLand, F);
			}
		}
		else if (Kit->ShaftUnit > 0.0)
		{
			// A base at the ground or the water line, then shaft units from the springing down into its plinth.
			FWbRailFrame Base = FWbRailFrame::Along(Joint, Along, Up);
			Base.O.Z = Surface;
			AddPiece(bWet ? Kit->BaseWater : Kit->BaseLand, Base);
			Info.Foot = Surface - Kit->BaseDepth;
			const double PlinthTop = Surface + Kit->BaseTop;
			int32 Unit = 0;
			for (double Z = Info.Top; Z > PlinthTop + 0.01 && Unit < 64; Z -= Kit->ShaftUnit, ++Unit)
			{
				// The units in turn, every second pair turned half round: the stones repeat only every fourth unit.
				const int32 K = Unit + j;
				FWbRailFrame Shaft = FWbRailFrame::Along(FVector(Joint.X, Joint.Y, Z), ((K / 2) % 2 == 1) ? -Along : Along, Up);
				AddPiece(Kit->Shafts[K % Kit->Shafts.Num()], Shaft);
			}
		}
		else
		{
			// One piece, in the spans' own frame. A bank higher than its top buries it, as the contract wants.
			AddPiece(Kit->Pier, FWbRailFrame::Along(Joint, Along, Up));
			Info.Foot = Level - Kit->PierDepth;
		}
		if (Info.Foot > Info.Ground + 0.05)
		{
			++Floating;
			Plan.Problems.Add(FString::Printf(TEXT("%s: the pier at %s does not reach the %s: its foot is %.2f m above it"), *Plan.Where, *At(Joint), bWet ? TEXT("bed") : TEXT("ground"), Info.Foot - Info.Ground));
		}
		if (bWet && Info.Water > Info.Top - 0.15)
		{
			++Drowned;
			Plan.Problems.Add(FString::Printf(TEXT("%s: the pier at %s is under water to %.2f m above the springing of its arches"), *Plan.Where, *At(Joint), Info.Water - Info.Top));
		}
		Plan.Joints.Add(Info);
	}

	// ---- An abutment at each end, its +Y into the bank.
	AddPiece(Kit->Abutment, FWbRailFrame::Along(Start + Along * Length, Along, Up));
	AddPiece(Kit->Abutment, FWbRailFrame::Along(Start, -Along, Up));
	for (int32 End = 0; End < 2; ++End)
	{
		const FVector Face = End == 0 ? Start : Start + Along * Length;
		const FVector Into = End == 0 ? -Along : Along;
		// The bank behind it carries the track on: it should stand about as high as the deck.
		const FVector Behind = Face + Into * FMath::Min(Kit->IntoBank, 4.0);
		const double Bank = Site.GroundAt(Behind.X, Behind.Y);
		if (Bank < Level - 1.0)
		{
			Plan.Problems.Add(FString::Printf(TEXT("%s: the %s abutment stands free: the ground behind it at %s is %.2f m below the deck"), *Plan.Where, End == 0 ? EndA : EndB, *At(Behind), Level - Bank));
		}
		const double Foot = Level - Kit->AbutmentDepth;
		const FVector Front = Face - Into * 0.5;
		const double GroundFront = Site.GroundAt(Front.X, Front.Y);
		if (Foot > GroundFront + 0.05)
		{
			Plan.Problems.Add(FString::Printf(TEXT("%s: the %s abutment does not reach the ground: its foot is %.2f m above it"), *Plan.Where, End == 0 ? EndA : EndB, Foot - GroundFront));
		}
	}
	if (Kit->bRetired)
	{
		Plan.Problems.Add(FString::Printf(TEXT("%s: drawn with the retired viaduct pieces (no bridge kit is imported yet)"), *Plan.Where));
	}
	Plan.Summary = FString::Printf(TEXT("%s: clearance %.1f m -> kit '%s': %d spans (%s), %d piers, %d pieces%s"), *Plan.Where, Plan.Clearance, *Kit->Name.ToString(), Spans.Num(),
		*FString::JoinBy(Spans, TEXT("+"), [](const FWbBridgeKit::FSpan& S) { return FString::Printf(TEXT("%.0f"), S.Module); }), JointAt.Num(), Plan.Pieces.Num(),
		Plan.Problems.Num() ? *FString::Printf(TEXT("; %d problems"), Plan.Problems.Num()) : TEXT(""));
	return Plan;
}

// ---- Structures the map places ------------------------------------------------------------------

bool WbSite::Before()
{
	return FWbTune::Get().F(TEXT("sitefit.before"), 0.0f) > 0.5f;
}

WbSite::FTiles WbSite::TilesOf(const FWbMapData& Map)
{
	const FWbMapData* M = &Map;
	FTiles Tiles;
	Tiles.Corner = [M](int32 X, int32 Y) { return int32(M->CornerAt(X, Y)); };
	Tiles.Water = [M](int32 X, int32 Y) { return M->IsWater(X, Y) ? int32(M->WaterLevel[M->TileIndex(X, Y)]) : MIN_int32; };
	return Tiles;
}

WbSite::FTiles WbSite::TilesOf(const wb::Map& Map)
{
	const wb::Map* M = &Map;
	FTiles Tiles;
	Tiles.Corner = [M](int32 X, int32 Y) { return int32(M->corner(FMath::Clamp(X, 0, M->width()), FMath::Clamp(Y, 0, M->height()))); };
	Tiles.Water = [M](int32 X, int32 Y) { return M->has_tile(X, Y) && M->tile(X, Y).ground == uint8(wb::Ground::Water) ? int32(M->tile(X, Y).water_level) : MIN_int32; };
	return Tiles;
}

bool WbSite::SeatHeight(FName Asset, const FVector2D& Pos, double BearingDeg, int32 FootW, int32 FootH, const FTiles& Tiles, double& OutZ)
{
	const FString Id = Asset.ToString();
	if (Id.StartsWith(TEXT("bridge_road_")))
	{
		if (Before()) { return false; }
		// As wb::present::road_bridge_level_m: the highest corner of the two rows the lane arrives on. Unturned
		// (the front facing south or north) the road runs north-south.
		const bool bTurned = FMath::Abs(FMath::Sin(FMath::DegreesToRadians(BearingDeg))) > 0.7;
		const int32 Fw = FMath::Max(bTurned ? FootH : FootW, 1), Fh = FMath::Max(bTurned ? FootW : FootH, 1);
		const int32 X0 = FMath::FloorToInt32(Pos.X / 8.0) - Fw / 2, Y0 = FMath::FloorToInt32(Pos.Y / 8.0) - Fh / 2;
		int32 Level = MIN_int32;
		if (!bTurned) { for (int32 X = X0; X <= X0 + Fw; ++X) { Level = FMath::Max3(Level, Tiles.Corner(X, Y0), Tiles.Corner(X, Y0 + Fh)); } }
		else { for (int32 Y = Y0; Y <= Y0 + Fh; ++Y) { Level = FMath::Max3(Level, Tiles.Corner(X0, Y), Tiles.Corner(X0 + Fw, Y)); } }
		OutZ = double(Level);
		return true;
	}
	if (Id.StartsWith(TEXT("weir_")))
	{
		// Its origin is on the crest at the upper water level: the higher of the waters that meet at it.
		int32 Level = MIN_int32;
		for (const double Dy : { -4.0, 4.0 })
		{
			for (const double Dx : { -4.0, 4.0 })
			{
				Level = FMath::Max(Level, Tiles.Water(FMath::FloorToInt32((Pos.X + Dx) / 8.0), FMath::FloorToInt32((Pos.Y + Dy) / 8.0)));
			}
		}
		if (Level == MIN_int32) { return false; }
		OutZ = double(Level);
		return true;
	}
	return false;
}

void WbSite::SeatMapStructures(TArray<FWbPlacement>& Placements, const FWbMapData& Map)
{
	const FTiles Tiles = TilesOf(Map);
	for (FWbPlacement& P : Placements)
	{
		double Z = 0.0;
		if (P.Pos.Z < -1e8 && SeatHeight(P.Asset, FVector2D(P.Pos.X, P.Pos.Y), P.Bearing, P.FootW, P.FootH, Tiles, Z))
		{
			UE_LOG(LogWb, Display, TEXT("LogWb: sitefit: %s at (%.1f, %.1f) stands at %.2f m"), *P.Asset.ToString(), P.Pos.X, P.Pos.Y, Z);
			P.Pos.Z = Z;
			P.bOnWater = false;
		}
	}
}

bool WbSite::WaterLine(const FWbAssetInfo& Info, const FVector2D& Pos, double OriginZ, const AWbTerrain* Terrain, FWbWeatherInstance& InOut)
{
	if (!Terrain || Info.Category == TEXT("rolling")) { return false; }
	const TSharedPtr<FJsonObject>* Water = nullptr;
	double Lower = 0.0;
	if (Info.Sidecar.IsValid() && Info.Sidecar->TryGetObjectField(TEXT("water"), Water) && (*Water)->TryGetNumberField(TEXT("lower_z"), Lower))
	{
		InOut.Ground = float(Lower);
		InOut.bInWater = true;
		return true;
	}
	float SD = 0.0f, WZ = 0.0f;
	if (!Terrain->GetLand().Shore(Pos.X, Pos.Y, SD, WZ) || SD >= 0.0f) { return false; }
	// In the water. The line only matters where the water meets the mesh.
	const double Line = double(WZ) - OriginZ;
	if (Info.BoundsM.IsValid && (Line < Info.BoundsM.Min.Z - 0.05 || Line > Info.BoundsM.Max.Z + 0.3)) { return true; }
	InOut.Ground = float(Line);
	InOut.bInWater = true;
	InOut.Damp = FMath::Max(InOut.Damp, 0.85f);
	return true;
}

void WbSite::AddPads(FWbMapData& Map)
{
	Map.Pads.Reset();
	if (Before()) { return; }
	const FTiles Tiles = TilesOf(Map);
	for (const FWbMapObject& Object : Map.Objects)
	{
		double Level = 0.0;
		const FString Id = Object.Asset.ToString();
		const bool bWeir = Id.StartsWith(TEXT("weir_")), bRoadBridge = Id.StartsWith(TEXT("bridge_road_"));
		if ((!bWeir && !bRoadBridge) || !SeatHeight(Object.Asset, Object.Pos, Object.Bearing, Object.FootW, Object.FootH, Tiles, Level)) { continue; }
		const double B = FMath::DegreesToRadians(double(Object.Bearing));
		const FVector2D Front(FMath::Sin(B), FMath::Cos(B));   // the way the asset's -Y faces: a bridge's road runs along it, a weir falls toward it
		if (bWeir)
		{
			// The map makes a weir as a sill in the river bed as high as the upper water; the stones go down into
			// the bed. Lower it under them: from behind the crest to past the apron's toe, to below the lowest stone.
			const FWbWeirPiece Piece = FWbWeirPiece::Of(Object.Asset);
			if (!Piece.bValid) { continue; }
			const FVector2D CrestX(-Front.Y, Front.X);   // the asset's +X
			const double Back = Piece.CrestBack + 0.8, Toe = -Piece.ApronEndY + 0.5;   // metres up and downstream of the crest line
			FWbPad Pad;
			Pad.bCut = true;
			Pad.From = Object.Pos + CrestX * Piece.BodyA + Front * ((Toe - Back) * 0.5);
			Pad.To = Object.Pos + CrestX * Piece.BodyB + Front * ((Toe - Back) * 0.5);
			Pad.HalfWidth = float((Toe + Back) * 0.5);
			Pad.Level = float(Level + Piece.Lower - 1.1);
			Pad.Down = Front;
			Pad.Crest = float(-(Toe - Back) * 0.5);
			Pad.WaterUpper = float(Level + Piece.Upper);
			Pad.WaterLower = float(Level + Piece.Lower);
			Map.Pads.Add(Pad);
			continue;
		}
		const FWbRailAssetDef& Def = WbRail::Asset(Object.Asset);
		// Where the bridge's own road ends (its anchors road_a, road_b), and where its footprint does.
		const double HalfBridge = Def.bValid ? FMath::Max(FMath::Abs(Def.Anchor(TEXT("road_a"), FVector(0, -4, 0)).Y), FMath::Abs(Def.Anchor(TEXT("road_b"), FVector(0, 4, 0)).Y)) : 4.0;
		const double HalfFoot = FMath::Max(int32(Object.FootH), 1) * 4.0;
		uint8 DeckKind = uint8(EWbGround::LaneDirt);
		for (const double End : { 1.0, -1.0 })
		{
			// From the edge of the footprint (the bank) to a hand's width under the bridge's first stones. A bridge
			// as long as its footprint needs no fill, but the lane must still arrive at its level: the pad is
			// then only that hand's width, and the land holds the lane's level up to it instead of falling to the water's edge.
			FWbPad Pad;
			Pad.From = Object.Pos + Front * (End * HalfFoot);
			Pad.To = Object.Pos + Front * (End * (FMath::Min(HalfBridge, HalfFoot) - 0.25));
			Pad.Level = float(Level - 0.03);
			// The lane's own ground, from the tile it arrives on.
			const FVector2D Lane = Object.Pos + Front * (End * (HalfFoot + 2.0));
			const int32 Tx = FMath::FloorToInt32(Lane.X / 8.0), Ty = FMath::FloorToInt32(Lane.Y / 8.0);
			const uint8 Kind = Map.HasTile(Tx, Ty) ? Map.Ground[Map.TileIndex(Tx, Ty)] : uint8(EWbGround::LaneDirt);
			Pad.Kind = (Kind == uint8(EWbGround::RoadCobble) || Kind == uint8(EWbGround::LaneDirt) || Kind == uint8(EWbGround::Paving) || Kind == uint8(EWbGround::Gravel)) ? Kind : uint8(EWbGround::LaneDirt);
			// A cobbled street is wider than a lane; neither is narrower than the bridge.
			Pad.HalfWidth = Pad.Kind == uint8(EWbGround::LaneDirt) ? 2.4f : 2.9f;
			if (Def.bValid && Def.Bounds.IsValid) { Pad.HalfWidth = FMath::Max(Pad.HalfWidth, float(Def.Bounds.Max.X) + 0.15f); }
			Map.Pads.Add(Pad);
			if (Pad.Kind != uint8(EWbGround::LaneDirt)) { DeckKind = Pad.Kind; }   // a paved lane at either end paves the bridge
			UE_LOG(LogWb, Display, TEXT("LogWb: sitefit: made ground for %s: the lane runs on from (%.1f, %.1f) to (%.1f, %.1f) at %.2f m"), *Object.Asset.ToString(), Pad.From.X, Pad.From.Y, Pad.To.X, Pad.To.Y, Pad.Level);
		}
		// The deck: the lane's kind and centre line run on across the bridge, for the land's own material on its
		// carriageway (AWbRailWorld puts it on the slot m_road). 4 m either side, so the kind map's two-metre
		// squares and its wandering borders stay off the carriageway.
		FWbPad Deck;
		Deck.bDeck = true;
		Deck.From = Object.Pos - Front * HalfFoot;
		Deck.To = Object.Pos + Front * HalfFoot;
		Deck.HalfWidth = 4.0f;
		Deck.Kind = DeckKind;
		// The street's setts end 2.55 m from its line; the carriageway is narrower (the parapets stand at the mesh's edge).
		const double Carriageway = Def.bValid && Def.Bounds.IsValid ? Def.Bounds.Max.X - 0.45 : 1.9;
		Deck.RoadNarrow = float(FMath::Clamp(2.4 - Carriageway, 0.0, 1.5));
		Map.Pads.Add(Deck);
	}
}

// ---- The check ----------------------------------------------------------------------------------

void FWbSiteFit::Begin(const wb::Map& Map, const wb::present::TrackGeometry& Geometry)
{
	Gauge.Reset();
	Grid.Reset();
	Items.Reset();
	Portals.Reset();
	Problems.Reset();
	// Too much track to sweep on every load (the scale spike's field): the check is for maps, not for that.
	double Total = 0.0;
	for (const wb::present::CentreLine& Line : Geometry.lines) { Total += Line.samples.empty() ? 0.0 : Line.samples.back().dist; }
	if (Total > FWbTune::Get().F(TEXT("sitefit.max_track_km"), 200.0f) * 1000.0) { return; }

	// The gauge of every centre line, a metre at a time. On a curve a long vehicle cuts the corner with
	// its middle and swings out with its ends: the box at each metre is as wide as the sweep of the
	// longest coach, riding on its pivots, makes it there.
	const double Step = 0.5;
	const int32 HalfPivots = FMath::RoundToInt32(VehiclePivots * 0.5 / Step), HalfBody = FMath::CeilToInt32(VehicleLength * 0.5 / Step);
	TArray<FVector> Pts;
	for (const wb::present::CentreLine& Line : Geometry.lines)
	{
		if (Line.samples.size() < 2) { continue; }
		FWbRailCurve Curve;
		Curve.Append(Line);
		const double Len = Curve.Length();
		const int32 Margin = HalfPivots + HalfBody;
		const int32 Count = FMath::CeilToInt32(Len / Step) + 1;
		// Points every half metre, running on past both ends along the end tangents (the line beyond is
		// another centre line, which is swept on its own).
		Pts.SetNum(Count + 2 * Margin);
		for (int32 i = 0; i < Pts.Num(); ++i)
		{
			FVector P, Tn;
			double Bank = 0.0;
			Curve.At((i - Margin) * Step, P, Tn, Bank);
			Pts[i] = P;
		}
		for (int32 i = 1; i < Count; i += 2)
		{
			const double D = FMath::Min(i * Step, Len);
			FVector P, Tn;
			double Bank = 0.0;
			Curve.At(D, P, Tn, Bank);
			const int32 Near = FMath::Clamp(Algo::UpperBound(Curve.S, D), 1, Curve.S.Num() - 1);
			if (Curve.Layer[Near] == wb::kLayerTunnel && Curve.Layer[Near - 1] == wb::kLayerTunnel) { continue; }   // in the bore
			const FVector R = FVector::CrossProduct(Tn, Up).GetSafeNormal();
			double Right = GaugeHalfWidth, LeftW = GaugeHalfWidth;
			// Every position of the vehicle that covers this metre: where its body's centre line passes it.
			for (int32 c = i - HalfBody; c <= i + HalfBody; ++c)
			{
				const FVector& A = Pts[c - HalfPivots + Margin];
				const FVector& B = Pts[c + HalfPivots + Margin];
				const FVector2D U = FVector2D(B.X - A.X, B.Y - A.Y).GetSafeNormal();
				const FVector2D ToP(P.X - A.X, P.Y - A.Y);
				const FVector2D Q = FVector2D(A.X, A.Y) + U * FVector2D::DotProduct(ToP, U);
				const double Lateral = (Q.X - P.X) * R.X + (Q.Y - P.Y) * R.Y;
				Right = FMath::Max(Right, Lateral + GaugeHalfWidth);
				LeftW = FMath::Max(LeftW, -Lateral + GaugeHalfWidth);
			}
			FGauge G;
			G.T = Tn.GetSafeNormal();
			G.R = R;
			G.N = FVector::CrossProduct(G.R, G.T);
			G.HalfWidth = float((Right + LeftW) * 0.5);
			G.C = P + G.R * ((Right - LeftW) * 0.5) + G.N * ((GaugeBottom + GaugeTop) * 0.5);
			G.On = FVector2f(float(P.X), float(P.Y));
			const int32 Index = Gauge.Add(G);
			Grid.FindOrAdd(TileKey(FMath::FloorToInt32(P.X / 8.0), FMath::FloorToInt32(P.Y / 8.0))).Add(Index);
		}
	}
}

void FWbSiteFit::Add(FName Asset, const FWbRailFrame& Frame, uint16 Station, bool bStands, bool bMapObject)
{
	FItem Item;
	Item.Asset = Asset;
	Item.Frame = Frame;
	Item.Station = Station;
	Item.bStands = bStands;
	Item.bMapObject = bMapObject;
	Items.Add(Item);
}

void FWbSiteFit::Near(const FBox& MapBox, TArray<int32>& Out) const
{
	Out.Reset();
	// A gauge box is filed under the tile of its track point and reaches less than 5 m from it.
	const int32 X0 = FMath::FloorToInt32((MapBox.Min.X - 5.0) / 8.0), X1 = FMath::FloorToInt32((MapBox.Max.X + 5.0) / 8.0);
	const int32 Y0 = FMath::FloorToInt32((MapBox.Min.Y - 5.0) / 8.0), Y1 = FMath::FloorToInt32((MapBox.Max.Y + 5.0) / 8.0);
	if ((X1 - X0 + 1) * (Y1 - Y0 + 1) > 4096) { return; }
	for (int32 Y = Y0; Y <= Y1; ++Y)
	{
		for (int32 X = X0; X <= X1; ++X)
		{
			if (const TArray<int32>* Cell = Grid.Find(TileKey(X, Y))) { Out.Append(*Cell); }
		}
	}
}

bool FWbSiteFit::Fouls(FName Asset, const FWbRailFrame& Frame, FString* OutWhy) const
{
	const FShape& Shape = ShapeOf(Asset);
	if (Shape.bIgnore || Gauge.Num() == 0) { return false; }
	TArray<int32> Candidates;
	const double HalfLen = 0.5, HalfHeight = (GaugeTop - GaugeBottom) * 0.5;
	// The worst of it, for the report: how far the thing stands in the gauge, or how far the gauge
	// leaves the way through a structure that has one.
	double Worst = -1.0;
	bool bWorstThrough = false;
	FVector2f WorstOn(0, 0);
	for (const FBox& Solid : Shape.Solids)
	{
		Near(MapBoxOf(Solid, Frame), Candidates);
		if (Candidates.Num() == 0) { continue; }
		const FObb Body = ObbOf(Solid, Frame, 0.02);
		for (const int32 Index : Candidates)
		{
			const FGauge& G = Gauge[Index];
			FObb Box;
			Box.C = G.C;
			Box.A[0] = G.R; Box.A[1] = G.T; Box.A[2] = G.N;
			Box.E[0] = G.HalfWidth; Box.E[1] = HalfLen; Box.E[2] = HalfHeight;
			if (!Overlap(Body, Box)) { continue; }
			double Measure = 0.0;
			if (Shape.Openings.Num() > 0)
			{
				// Through an opening the structure leaves for the track? How far the gauge reaches out of the best of them.
				double Best = TNumericLimits<double>::Max();
				for (const FBox& Opening : Shape.Openings)
				{
					double Out = 0.0;
					for (int32 k = 0; k < 8; ++k)
					{
						const FVector Corner = ToAsset(Frame, G.C + G.R * ((k & 1) ? G.HalfWidth : -G.HalfWidth) + G.T * ((k & 2) ? HalfLen : -HalfLen) + G.N * ((k & 4) ? HalfHeight : -HalfHeight));
						Out = FMath::Max(Out, FMath::Max3(Opening.Min.X - Corner.X, Opening.Min.Y - Corner.Y, Opening.Min.Z - Corner.Z));
						Out = FMath::Max(Out, FMath::Max3(Corner.X - Opening.Max.X, Corner.Y - Opening.Max.Y, Corner.Z - Opening.Max.Z));
					}
					Best = FMath::Min(Best, Out);
				}
				if (Best <= 0.03) { continue; }
				Measure = Best;
			}
			else
			{
				// How far it reaches into the gauge, sideways.
				double Reach = 0.0;
				for (int32 a = 0; a < 3; ++a) { Reach += Body.E[a] * FMath::Abs(FVector::DotProduct(Body.A[a], G.R)); }
				Measure = FMath::Min(G.HalfWidth + Reach - FMath::Abs(FVector::DotProduct(Body.C - G.C, G.R)), 2.0 * G.HalfWidth);
			}
			if (!OutWhy) { return true; }
			if (Measure > Worst) { Worst = Measure; bWorstThrough = Shape.Openings.Num() > 0; WorstOn = G.On; }
		}
	}
	if (Worst < 0.0) { return false; }
	*OutWhy = bWorstThrough
		? FString::Printf(TEXT("the loading gauge of the track at (%.1f, %.1f) reaches %.2f m outside the way through it"), WorstOn.X, WorstOn.Y, Worst)
		: FString::Printf(TEXT("stands %.2f m inside the loading gauge of the track at (%.1f, %.1f)"), Worst, WorstOn.X, WorstOn.Y);
	return true;
}

bool FWbSiteFit::InsideAny(const FVector& Point, const TCHAR* Prefix, FName* OutAsset) const
{
	for (const FItem& Item : Items)
	{
		if (!Item.Asset.ToString().StartsWith(Prefix)) { continue; }
		if (FVector::DistSquared2D(Point, Item.Frame.O) > 20.0 * 20.0) { continue; }
		const FVector Local = ToAsset(Item.Frame, Point);
		for (const FBox& Solid : ShapeOf(Item.Asset).Solids)
		{
			if (Solid.IsInsideOrOn(Local))
			{
				if (OutAsset) { *OutAsset = Item.Asset; }
				return true;
			}
		}
	}
	return false;
}

int32 FWbSiteFit::Run(const wb::Map& Map, const FWbSite& Site)
{
	const double T0 = FPlatformTime::Seconds();
	int32 Checked = 0;
	for (const FItem& Item : Items)
	{
		const FShape& Shape = ShapeOf(Item.Asset);
		const FString Name = FString::Printf(TEXT("%s at %s"), *Item.Asset.ToString(), *At(Item.Frame.O));
		++Checked;

		// 1. Every track's loading gauge.
		FString Why;
		if (Fouls(Item.Asset, Item.Frame, &Why)) { Problems.Add(FString::Printf(TEXT("%s%s %s"), *Name, Why.StartsWith(TEXT("the ")) ? TEXT(":") : TEXT(""), *Why)); }

		// 2. A station's own things stay on the station's tiles.
		if (Item.Station != 0)
		{
			for (const FBox& Solid : Shape.Solids)
			{
				bool bOut = false;
				for (int32 k = 0; k < 4 && !bOut; ++k)
				{
					// The footprint's corners, pulled in a hand's width so a face on the tile edge is inside.
					const FVector Corner((k & 1) ? Solid.Max.X - 0.05 : Solid.Min.X + 0.05, (k & 2) ? Solid.Max.Y - 0.05 : Solid.Min.Y + 0.05, 0.0);
					const FVector P = Item.Frame.Point(Corner);
					const int32 Tx = FMath::FloorToInt32(P.X / 8.0), Ty = FMath::FloorToInt32(P.Y / 8.0);
					if (!Map.has_tile(Tx, Ty) || Map.tile(Tx, Ty).station != Item.Station)
					{
						Problems.Add(FString::Printf(TEXT("%s reaches out of its station onto tile (%d, %d)"), *Name, Tx, Ty));
						bOut = true;
					}
				}
				if (bOut) { break; }
			}
		}

		// 3. What stands on the ground: not in the air, not in the earth, not in the water, not inside a platform.
		if (Item.bStands)
		{
			const FVector O = Item.Frame.O;
			const double Ground = Site.GroundAt(O.X, O.Y), Water = Site.WaterAt(O.X, O.Y);
			if (O.Z > Ground + 0.30) { Problems.Add(FString::Printf(TEXT("%s floats %.2f m above the ground"), *Name, O.Z - Ground)); }
			else if (O.Z < Ground - 0.40) { Problems.Add(FString::Printf(TEXT("%s is buried %.2f m"), *Name, Ground - O.Z)); }
			if (Water > Ground + 0.15) { Problems.Add(FString::Printf(TEXT("%s stands in %.2f m of water"), *Name, Water - Ground)); }
			FName Inside;
			if (!Item.Asset.ToString().StartsWith(TEXT("platform_")) && InsideAny(O + FVector(0, 0, 0.5), TEXT("platform_"), &Inside))
			{
				Problems.Add(FString::Printf(TEXT("%s stands inside %s"), *Name, *Inside.ToString()));
			}
		}

		// 4. A road bridge the map places: the lane meets it at both ends, and its arch springs from above the water.
		const FString Id = Item.Asset.ToString();
		if (Id.StartsWith(TEXT("bridge_road_")))
		{
			const FWbRailAssetDef& Def = WbRail::Asset(Item.Asset);
			for (const TCHAR* End : { TEXT("road_a"), TEXT("road_b") })
			{
				if (!Def.Anchors.Contains(FName(End))) { continue; }
				const FVector A = Def.Anchor(End);
				const FVector P = Item.Frame.Point(A + FVector(0, A.Y < 0.0 ? -0.6 : 0.6, 0));   // on the lane, just off the bridge
				const double Ground = Site.GroundAt(P.X, P.Y);
				if (FMath::Abs(Ground - P.Z) > 0.35)
				{
					Problems.Add(FString::Printf(TEXT("%s: the lane at %s is %.2f m %s the bridge's road (%s)"), *Name, *At(P), FMath::Abs(Ground - P.Z), Ground > P.Z ? TEXT("above") : TEXT("below"), End));
				}
			}
			// Its notes: the arch springs 1.9 m below the road. (No field says so yet; a bridge that has "site": {"springing_z": ...} is read from that.)
			double Springing = -1.9;
			const FWbAssetInfo* Info = FWbAssets::Get().Find(Item.Asset);
			const TSharedPtr<FJsonObject>* SiteObj = nullptr;
			if (Info && Info->Sidecar.IsValid() && Info->Sidecar->TryGetObjectField(TEXT("site"), SiteObj)) { (*SiteObj)->TryGetNumberField(TEXT("springing_z"), Springing); }
			const double Water = Site.WaterAt(Item.Frame.O.X, Item.Frame.O.Y);
			const double SpringZ = Item.Frame.O.Z + Springing;
			if (Water > SpringZ + 0.10)
			{
				Problems.Add(FString::Printf(TEXT("%s: the water (%.2f m) stands %.2f m above the springing of its arch (road at %.2f m): the road must be %.1f m above the water"), *Name, Water, Water - SpringZ, Item.Frame.O.Z, -Springing));
			}
			if (Water > Item.Frame.O.Z - 0.3) { Problems.Add(FString::Printf(TEXT("%s: its road is %.2f m under water"), *Name, Water - Item.Frame.O.Z)); }
		}
		// 5. A weir: its crest at the upper water, the lower water a metre below (the contract of weir_a).
		if (Id.StartsWith(TEXT("weir_")) && !Id.Contains(TEXT("_end")))
		{
			const FVector Above = Item.Frame.Point(FVector(0, 7, 0)), Below = Item.Frame.Point(FVector(0, -9, 0));
			const double Upper = Site.WaterAt(Above.X, Above.Y), Lower = Site.WaterAt(Below.X, Below.Y);
			if (Upper < FWbSite::NoWater * 0.5 || Lower < FWbSite::NoWater * 0.5) { Problems.Add(FString::Printf(TEXT("%s: no water %s it"), *Name, Upper < FWbSite::NoWater * 0.5 ? TEXT("above") : TEXT("below"))); }
			else
			{
				if (FMath::Abs(Upper - Item.Frame.O.Z) > 0.08) { Problems.Add(FString::Printf(TEXT("%s: its crest is %.2f m %s the water above it"), *Name, FMath::Abs(Upper - Item.Frame.O.Z), Upper > Item.Frame.O.Z ? TEXT("under") : TEXT("over"))); }
				if (FMath::Abs((Upper - Lower) - 1.0) > 0.2) { Problems.Add(FString::Printf(TEXT("%s: the water drops %.2f m over it, the weir is built for 1 m"), *Name, Upper - Lower)); }
			}
		}
	}

	// 6. Tunnel portals: the hill really covers the bore behind the face, and does not pour over the wall.
	for (const FPortal& Portal : Portals)
	{
		const FWbRailAssetDef& Def = WbRail::Asset(TEXT("tunnel_portal_a"));
		const double WallTop = Def.bValid && Def.Bounds.IsValid ? Def.Bounds.Max.Z : 8.7;
		const FVector In = Portal.Frame.Point(FVector(0, 4.0, 0));       // 4 m into the hill, over the bore
		const FVector Face = Portal.Frame.Point(FVector(0, 0.2, 0));
		const double Cover = Site.GroundAt(In.X, In.Y) - Portal.Frame.O.Z;
		const double AtFace = Site.GroundAt(Face.X, Face.Y) - Portal.Frame.O.Z;
		if (Cover < 5.0) { Problems.Add(FString::Printf(TEXT("tunnel portal at %s (%s): only %.2f m of hill over the bore behind its face"), *At(Portal.Frame.O), *Portal.Where, Cover)); }
		if (AtFace > WallTop + 2.5) { Problems.Add(FString::Printf(TEXT("tunnel portal at %s (%s): the hill stands %.2f m above the top of its wall"), *At(Portal.Frame.O), *Portal.Where, AtFace - WallTop)); }
		const FVector Out = Portal.Frame.Point(FVector(0, -3.0, 0));
		const double Mouth = Site.GroundAt(Out.X, Out.Y) - Portal.Frame.O.Z;
		if (Mouth > 0.6) { Problems.Add(FString::Printf(TEXT("tunnel portal at %s (%s): %.2f m of ground on the track in front of it"), *At(Portal.Frame.O), *Portal.Where, Mouth)); }
		++Checked;
	}

	for (const FString& Line : Problems) { UE_LOG(LogWb, Warning, TEXT("LogWb: sitefit: %s"), *Line); }
	UE_LOG(LogWb, Display, TEXT("LogWb: sitefit: %d problems (%d things checked against %d m of track, %.1f ms)"), Problems.Num(), Checked, Gauge.Num(), (FPlatformTime::Seconds() - T0) * 1000.0);
	return Problems.Num();
}
