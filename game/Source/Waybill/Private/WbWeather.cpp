#include "WbWeather.h"
#include "WbProfile.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbObjects.h"
#include "WbSky.h"
#include "WbTune.h"

#include "Dom/JsonObject.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/Crc.h"

namespace
{
	uint32 Mix(uint32 H)
	{
		H ^= H >> 16; H *= 0x7FEB352Du; H ^= H >> 15; H *= 0x846CA68Bu; H ^= H >> 16;
		return H;
	}

	float U01(uint32 Seed, uint32 Salt)
	{
		return float(Mix(Seed * 0x9E3779B9u + Salt * 0x85EBCA6Bu + 0x165667B1u) & 0xFFFFFF) / float(0x1000000);
	}

	/**
	 * How far the instances of a kind stray from its age. The age itself is the asset's own
	 * (the importer writes it into the manifest from recipe.json, or from the sidecar's "age");
	 * the ages here are only the fallback for a manifest that has none.
	 */
	struct FKind { const TCHAR* Prefix; float Age; float Spread; };
	const FKind Kinds[] =
	{
		{ TEXT("loco_express"), 0.25f, 0.05f },     // the best kept thing on the map
		{ TEXT("tender_"), 0.25f, 0.05f },
		{ TEXT("loco_"), 0.75f, 0.10f },
		{ TEXT("coach_"), 0.40f, 0.10f },
		{ TEXT("wagon_"), 0.70f, 0.18f },           // nobody cleans a goods wagon
		{ TEXT("track_"), 0.45f, 0.05f },
		{ TEXT("station_"), 0.45f, 0.06f },
		{ TEXT("platform_"), 0.45f, 0.05f },
		{ TEXT("viaduct_"), 0.70f, 0.05f },
		{ TEXT("church"), 0.70f, 0.08f },
		{ TEXT("house_"), 0.50f, 0.30f },           // one freshly painted, one that has not seen a brush in thirty years
		{ TEXT("farm"), 0.65f, 0.22f },
		{ TEXT("barn"), 0.65f, 0.22f },
		{ TEXT("shop_"), 0.45f, 0.25f },
		{ TEXT("inn_"), 0.50f, 0.20f },
		{ TEXT("prop_village_"), 0.50f, 0.28f },
		{ TEXT("prop_"), 0.55f, 0.25f },
	};

	void KindOf(const FWbAssetInfo& Info, float& Age, float& Spread, bool& bChain)
	{
		// A wheelset is as old as the wagon it runs under.
		const FString Id = (Info.PartOf.IsNone() ? Info.Id : Info.PartOf).ToString();
		Age = 0.5f; Spread = 0.12f; bChain = false;
		for (const FKind& K : Kinds)
		{
			if (Id.StartsWith(K.Prefix))
			{
				Age = K.Age; Spread = K.Spread;
				break;
			}
		}
		const TSharedPtr<FJsonObject>* Wx = nullptr;
		if (Info.Sidecar.IsValid() && Info.Sidecar->TryGetObjectField(TEXT("wx"), Wx))
		{
			double A = Age;
			if ((*Wx)->TryGetNumberField(TEXT("age"), A)) { Age = float(A); }
			(*Wx)->TryGetBoolField(TEXT("world"), bChain);
		}
		else
		{
			bChain = Id.StartsWith(TEXT("track_")) || Id.StartsWith(TEXT("platform_")) || Id.StartsWith(TEXT("viaduct_"));
		}
	}
}

FWbWeatherInstance WbWeather::ForPlaced(const FWbAssetInfo& Info, const FVector& MapPos, float NearWater)
{
	float Age, Spread; bool bChain;
	KindOf(Info, Age, Spread, bChain);
	// Chained pieces share their numbers over a stretch of about a hundred metres; everything else is its own.
	const double Cell = bChain ? 96.0 : 0.25;
	uint32 H = Mix(uint32(FMath::FloorToInt32(MapPos.X / Cell)) * 73856093u ^ uint32(FMath::FloorToInt32(MapPos.Y / Cell)) * 19349663u);
	if (!bChain)
	{
		H = Mix(H ^ FCrc::StrCrc32(*(Info.PartOf.IsNone() ? Info.Id : Info.PartOf).ToString()));
	}
	FWbWeatherInstance W;
	W.Age = FMath::Clamp(Age + Spread * (2.0f * U01(H, 1) - 1.0f), 0.03f, 0.97f);
	W.Damp = FMath::Clamp(0.30f + 0.16f * (U01(H, 2) - 0.5f) + 0.45f * FMath::Clamp(NearWater, 0.0f, 1.0f), 0.0f, 1.0f);
	W.Soot = FMath::Clamp(0.50f + 0.50f * (U01(H, 3) - 0.5f), 0.0f, 1.0f);
	W.Seed = FMath::FloorToFloat(U01(H, 4) * 997.0f);
	return W;
}

FWbWeatherInstance WbWeather::ForVehicle(const FWbAssetInfo& Info, uint32 VehicleKey, double KmSinceCleaned, double YearsSincePaint)
{
	float Age, Spread; bool bChain;
	KindOf(Info, Age, Spread, bChain);
	const uint32 H = Mix(VehicleKey * 2654435761u ^ FCrc::StrCrc32(*(Info.PartOf.IsNone() ? Info.Id : Info.PartOf).ToString()));
	FWbWeatherInstance W;
	W.Age = YearsSincePaint >= 0.0 ? float(FMath::Clamp(YearsSincePaint / 14.0, 0.0, 1.0)) : FMath::Clamp(Age + Spread * (2.0f * U01(H, 1) - 1.0f), 0.03f, 0.97f);
	if (KmSinceCleaned >= 0.0)
	{
		// Dirt rises with distance run and is washed off at the shed: soot from 0.1, and the road dust with it.
		const float Run = 1.0f - FMath::Exp(-float(KmSinceCleaned) / 450.0f);
		W.Soot = 0.10f + 0.90f * Run;
		W.Age = FMath::Clamp(W.Age + 0.20f * Run, 0.0f, 1.0f);
	}
	else
	{
		W.Soot = FMath::Clamp(0.05f + 0.50f * Age + 0.10f * (U01(H, 3) - 0.5f), 0.0f, 1.0f);       // the express about 0.2, a goods engine 0.45
	}
	// How weathered the rolling stock is shown, as a share of what its kind and its run give it
	// (1 = as the weathering decides). Read when a train's instances are laid out, so set it in a tune
	// file given at start, not live.
	// rail (after the player played the build): at 1 the express's coaches were streaked grey-brown with
	// blind windows, a train left in a siding for years. The film used a half and looked right, so
	// that is the default: a work-stained train in service, not a wreck.
	W.Age *= FWbTune::Get().F(TEXT("wx.vehicle_age"), 0.5f);
	W.Soot *= FWbTune::Get().F(TEXT("wx.vehicle_soot"), 0.5f);
	W.Damp = 0.30f;
	W.Seed = FMath::FloorToFloat(U01(H, 4) * 997.0f);
	return W;
}

void WbWeather::Write(float* Custom, const FWbWeatherInstance& W)
{
	Custom[FirstFloat + 0] = W.Age;
	Custom[FirstFloat + 1] = W.Damp;
	Custom[FirstFloat + 2] = W.Soot;
	Custom[FirstFloat + 3] = W.Seed;
	Custom[FirstFloat + 4] = W.Ground > -500.0f && W.bInWater ? W.Ground + 2000.0f : W.Ground;   // rail (site fit): 2000 more = the line is water
}

void WbWeather::Fill(float* Custom, float Random, float Shade, const FWbWeatherInstance& W)
{
	Custom[0] = Random;
	Custom[1] = Shade;
	Custom[2] = Custom[3] = Custom[4] = Custom[5] = 0.0f;     // no bend
	Custom[6] = 1.0f;                                         // length scale
	Write(Custom, W);
}

// ------------------------------------------------------------------------------------------

AWbWeather::AWbWeather()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AWbWeather::BeginPlay()
{
	Super::BeginPlay();
	Collection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Generated/Materials/MPC_Weather.MPC_Weather"));
	if (!Collection)
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: MPC_Weather not found: run Tools/Editor/build_materials.py (assets weather with the material defaults)"));
	}
	Publish();
}

void AWbWeather::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(Weather);
	Publish();
}

void AWbWeather::Publish()
{
	UMaterialParameterCollectionInstance* P = Collection ? GetWorld()->GetParameterCollectionInstance(Collection) : nullptr;
	if (!P)
	{
		return;
	}
	const FWbTune& T = FWbTune::Get();
	float Damp = T.F(TEXT("wx.damp"), 0.0f);
	if (const AWbSky* Sky = AWbSky::Get(this))
	{
		Damp += 0.35f * Sky->GetState().Snow;       // snow and thaw: everything porous is wet
	}
	P->SetScalarParameterValue(TEXT("WxDampGlobal"), Damp);
	P->SetScalarParameterValue(TEXT("WxAgeBias"), T.F(TEXT("wx.age_bias"), 0.0f));
	P->SetScalarParameterValue(TEXT("WxAgeOverride"), T.F(TEXT("wx.age"), -1.0f));
	P->SetScalarParameterValue(TEXT("WxSootOverride"), T.F(TEXT("wx.soot"), -1.0f));
	P->SetScalarParameterValue(TEXT("WxOff"), T.F(TEXT("wx.off"), 0.0f));
	P->SetScalarParameterValue(TEXT("WxYear"), T.F(TEXT("wx.year"), 1905.0f));   // colour: the game's year, for the paint schemes
	P->SetScalarParameterValue(TEXT("WxDetail"), T.F(TEXT("wx.detail"), 1.0f));
	P->SetScalarParameterValue(TEXT("WxLodBias"), T.F(TEXT("wx.lod_bias"), 0.5f));
	P->SetScalarParameterValue(TEXT("WxMossPatch"), T.F(TEXT("wx.moss_patch"), 0.6f));
	P->SetScalarParameterValue(TEXT("WxStreakVary"), T.F(TEXT("wx.streak_vary"), 1.0f));
	P->SetScalarParameterValue(TEXT("WxNearBreak"), T.F(TEXT("wx.near_break"), 1.0f));
	P->SetScalarParameterValue(TEXT("WxInstGain"), T.F(TEXT("wx.inst_gain"), 1.0f));   // colour: no two buildings alike
	P->SetScalarParameterValue(TEXT("WxPaintDebug"), T.F(TEXT("wx.paint_debug"), 0.0f));   // colour: 1 shows the paint codes in flat colours
	const double North = FMath::DegreesToRadians(T.F(TEXT("wx.north"), 0.0f));
	P->SetVectorParameterValue(TEXT("WxNorth"), FLinearColor(float(FMath::Sin(North)), float(FMath::Cos(North)), 0.0f, 0.0f));     // map axes: x east, y north
	P->SetVectorParameterValue(TEXT("WxGainA"), T.C(TEXT("wx.gain_a"), FLinearColor(1.0f, 1.0f, 1.0f, 1.0f)));
	P->SetVectorParameterValue(TEXT("WxGainB"), T.C(TEXT("wx.gain_b"), FLinearColor(1.0f, 1.0f, 1.0f, 1.0f)));
}

// ------------------------------------------------------------------------------------------
// The proof scene

TArray<FWbPlacement> WbWeather::ProofScene(FString& Shots, double GroundZ)
{
	FWbAssets& Assets = FWbAssets::Get();
	TArray<FWbPlacement> Out;
	uint32 Counter = 0;
	const double RailTop = 0.45;

	auto Put = [&](const TCHAR* Id, double X, double Y, float Bearing = 180.0f, double Lift = 0.0) -> bool
	{
		if (!Assets.Find(FName(Id)))
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: proof scene: no asset %s"), Id);
			return false;
		}
		FWbPlacement P;
		P.Asset = FName(Id);
		P.Pos = FVector(X, Y, -1e9);
		P.Bearing = Bearing;
		P.Lift = float(Lift);
		P.Seed = Mix(++Counter * 7919u + 13u);
		Out.Add(P);
		return true;
	};
	auto Length = [&](const TCHAR* Id, double Default)
	{
		double L = Default;
		const FWbAssetInfo* Info = Assets.Find(FName(Id));
		if (Info && Info->Sidecar.IsValid()) { Info->Sidecar->TryGetNumberField(TEXT("length"), L); }
		return L;
	};
	// The centre of an asset's bounds at a third of its height, as the Blender game camera aims (wb.gamecam).
	auto Aim = [&](const TCHAR* Id, double X, double Y, double Lift = 0.0)
	{
		FVector A(X, Y, 2.0 + Lift);
		if (const FWbAssetInfo* Info = Assets.Find(FName(Id)))
		{
			const FBox& B = Info->BoundsM;
			A = FVector(X + B.GetCenter().X, Y + B.GetCenter().Y, Lift + B.Min.Z + B.GetSize().Z / 3.0);
		}
		return A;
	};

	struct FCam { const TCHAR* Name; double Dist, Fov, Pitch; };
	// wb.py SHOTS: far 150 m with a 135 mm lens (15.2 degrees across), near 30 m with an 85 mm lens (23.9), 40 and 32 degrees down.
	const FCam Far{ TEXT("far"), 150.0, 15.2, 40.0 }, Near{ TEXT("near"), 30.0, 23.9, 32.0 };
	Shots = TEXT("# Generated by -wxscene: the weathering proof. Clean, then age 0.2, 0.5 and 0.9, from the Blender proof's cameras.\n");
	auto Shoot = [&](const TCHAR* Subject, const FVector& Look, const FCam& Cam, bool bAllAges, double Bearing = 45.0, double Blur = 0.5)
	{
		struct FVariant { const TCHAR* Tag; int32 Off; float Age; };
		static const FVariant Variants[] = { { TEXT("a_before"), 1, -1.0f }, { TEXT("b_age20"), 0, 0.2f }, { TEXT("c_age50"), 0, 0.5f }, { TEXT("d_age90"), 0, 0.9f } };
		for (const FVariant& V : Variants)
		{
			if (!bAllAges && (V.Age == 0.2f || V.Age == 0.9f))
			{
				continue;
			}
			Shots += FString::Printf(TEXT("shot %s_%s_%s dur=1 look=%.2f,%.2f,%.2f dist=%.1f bearing=%.1f pitch=%.1f fov=%.1f blur=%.2f\nat 0 cmd wb.Set wx.off %d\nat 0 cmd wb.Set wx.age %.2f\n"),
				Subject, Cam.Name, V.Tag, Look.X, Look.Y, Look.Z + GroundZ, Cam.Dist, Bearing, Cam.Pitch, Cam.Fov, Blur, V.Off, V.Age);
		}
	};
	auto TrackRun = [&](double X, double Y0, int32 Count)
	{
		for (int32 i = 0; i < Count; ++i) { Put(TEXT("track_panel_8m"), X, Y0 + 8.0 * i); }
	};

	// ---- the subjects of the Blender proof, each on its own, as proof.py lays them out (front to the south)
	const double Row = 110.0;
	double X = 60.0;
	// express and tender on three panels
	TrackRun(X, Row - 7.5, 3);
	Put(TEXT("loco_express_a"), X, Row, 180.0f, RailTop);
	Put(TEXT("tender_a"), X, Row + 8.25, 180.0f, RailTop);
	Shoot(TEXT("01_loco"), FVector(X, Row + 1.5, RailTop + 1.4), Far, false);
	Shoot(TEXT("01_loco"), FVector(X, Row + 1.5, RailTop + 1.4), Near, true);
	Shoot(TEXT("01_loco"), FVector(X + 0.3, Row - 2.4, RailTop + 1.9), FCam{ TEXT("macro"), 12.0, 23.9, 22.0 }, false);
	X += 62.0;
	TrackRun(X, Row - 12.0, 3);
	Put(TEXT("coach_a"), X, Row, 180.0f, RailTop);
	Shoot(TEXT("02_coach"), FVector(X, Row, RailTop + 1.6), Far, false);
	Shoot(TEXT("02_coach"), FVector(X, Row, RailTop + 1.6), Near, true);
	X += 62.0;
	TrackRun(X, Row - 12.0, 3);
	Shoot(TEXT("03_track"), FVector(X, Row, 0.3), Far, false);
	Shoot(TEXT("03_track"), FVector(X, Row, 0.3), Near, true);
	X += 62.0;
	Put(TEXT("house_cottage_a"), X, Row);
	Shoot(TEXT("04_cottage"), Aim(TEXT("house_cottage_a"), X, Row), Far, false);
	Shoot(TEXT("04_cottage"), Aim(TEXT("house_cottage_a"), X, Row), Near, true);
	X += 62.0;
	Put(TEXT("house_terrace_a"), X, Row);
	Shoot(TEXT("05_terrace"), Aim(TEXT("house_terrace_a"), X, Row), Far, false);
	Shoot(TEXT("05_terrace"), Aim(TEXT("house_terrace_a"), X, Row), Near, true);
	X += 66.0;
	Put(TEXT("station_building_a"), X, Row);
	Shoot(TEXT("06_station"), Aim(TEXT("station_building_a"), X, Row), Far, false);
	Shoot(TEXT("06_station"), Aim(TEXT("station_building_a"), X, Row), Near, true);
	X += 84.0;
	for (int32 i = 0; i < 3; ++i) { Put(TEXT("viaduct_arch_8m"), X, Row + 8.0 * (i - 1), 180.0f, 17.0); }
	Shoot(TEXT("07_viaduct"), FVector(X, Row, 9.0), FCam{ TEXT("far"), 260.0, 15.2, 34.0 }, false);
	Shoot(TEXT("07_viaduct"), FVector(X, Row, 9.0), FCam{ TEXT("near"), 70.0, 23.9, 24.0 }, true);

	// ---- a small station: the line runs east to west, the platform and the building on its north side
	const double Ty = 330.0, Sx = 250.0;
	for (int32 i = 0; i < 26; ++i)
	{
		Put(TEXT("track_panel_8m"), 150.0 + 8.0 * i, Ty, 270.0f);              // the main line
		if (i >= 2 && i < 20) { Put(TEXT("track_panel_8m"), 150.0 + 8.0 * i, Ty - 5.0, 270.0f); }       // the goods road
	}
	Put(TEXT("station_building_a"), Sx, Ty + 8.0);
	// Platform modules: 8 m along their own Y, the platform on their +X side, so the front faces east for a platform to the north.
	static const TCHAR* Platform[] = { TEXT("platform_ramp_8m"), TEXT("platform_side_8m"), TEXT("platform_side_8m"), TEXT("platform_side_plain_8m"),
		TEXT("platform_side_plain_8m"), TEXT("platform_side_8m"), TEXT("platform_side_8m"), TEXT("platform_ramp_8m_m") };
	for (int32 i = 0; i < 8; ++i) { Put(Platform[i], Sx - 28.0 + 8.0 * i, Ty, 90.0f); }
	// The express stands at the platform, heading east: engine, tender, three coaches.
	{
		static const TCHAR* Train[] = { TEXT("loco_express_a"), TEXT("tender_a"), TEXT("coach_a"), TEXT("coach_a"), TEXT("coach_brake_a") };
		double At = Sx + 12.0, Half = Length(Train[0], 9.6) * 0.5;
		for (int32 i = 0; i < 5; ++i)
		{
			const double L = Length(Train[i], 9.6);
			if (i > 0) { At -= Half + L * 0.5; Half = L * 0.5; }
			Put(Train[i], At, Ty, 90.0f, RailTop);
		}
	}
	// A goods train waits on the other road, heading west: the tank engine and the worst kept wagons on the map.
	{
		static const TCHAR* Train[] = { TEXT("loco_tank_a"), TEXT("wagon_coal_a"), TEXT("wagon_coal_a"), TEXT("wagon_van_a"), TEXT("wagon_coal_a"), TEXT("wagon_van_a"), TEXT("wagon_brake_a") };
		double At = Sx - 84.0, Half = Length(Train[0], 9.0) * 0.5;
		for (int32 i = 0; i < 7; ++i)
		{
			const double L = Length(Train[i], 6.0);
			if (i > 0) { At += Half + L * 0.5; Half = L * 0.5; }
			Put(Train[i], At, Ty - 5.0, 270.0f, RailTop);
		}
	}
	// Along the line
	Put(TEXT("signal_box_a"), Sx + 46.0, Ty + 7.5);
	Put(TEXT("water_tower_a"), Sx - 42.0, Ty + 8.0);
	Put(TEXT("prop_rail_water_crane"), Sx + 38.0, Ty + 2.6);
	Put(TEXT("prop_rail_signal_semaphore_a"), Sx + 62.0, Ty + 2.6, 270.0f);
	for (int32 i = 0; i < 12; ++i) { Put(TEXT("prop_rail_fence_8m"), 190.0 + 8.0 * i, Ty - 9.5, 0.0f); }
	for (int32 i = 0; i < 4; ++i) { Put(TEXT("prop_rail_telegraph_pole"), 176.0 + 48.0 * i, Ty - 8.6); }
	// On the platform (its top is 1.4 m above the ground)
	const double Top = 1.4;
	Put(TEXT("prop_life_lamp_gas_a"), Sx - 15.0, Ty + 3.5, 180.0f, Top);
	Put(TEXT("prop_life_lamp_gas_a"), Sx + 13.0, Ty + 3.5, 180.0f, Top);
	Put(TEXT("prop_life_bench_a"), Sx - 9.5, Ty + 3.55, 180.0f, Top);
	Put(TEXT("prop_life_trunks"), Sx + 4.5, Ty + 3.2, 165.0f, Top);
	Put(TEXT("prop_life_luggage_trolley"), Sx + 7.6, Ty + 2.9, 100.0f, Top);
	Put(TEXT("prop_life_milk_churns"), Sx + 10.2, Ty + 3.5, 200.0f, Top);
	Put(TEXT("prop_life_crates"), Sx - 18.5, Ty + 3.3, 190.0f, Top);
	Put(TEXT("person_stationmaster_a"), Sx + 2.0, Ty + 2.6, 200.0f, Top);
	Put(TEXT("person_porter_a"), Sx + 6.4, Ty + 3.1, 250.0f, Top);
	Put(TEXT("person_woman_a"), Sx - 3.0, Ty + 3.0, 170.0f, Top);
	Put(TEXT("person_man_b"), Sx - 4.0, Ty + 3.2, 150.0f, Top);
	Put(TEXT("person_seated_a"), Sx - 9.5, Ty + 3.5, 180.0f, Top);
	Put(TEXT("person_guard_a"), Sx - 22.0, Ty + 2.7, 120.0f, Top);
	// The village street behind the station: a terrace row and three cottages, each its own age
	static const TCHAR* Terrace[] = { TEXT("house_terrace_a"), TEXT("house_terrace_b"), TEXT("house_terrace_a"), TEXT("house_terrace_b") };
	for (int32 i = 0; i < 4; ++i) { Put(Terrace[i], Sx - 50.0 + 8.0 * i, Ty + 36.0); }
	Put(TEXT("house_cottage_a"), Sx + 2.0, Ty + 37.0);
	Put(TEXT("house_cottage_b"), Sx + 14.0, Ty + 36.0);
	Put(TEXT("house_cottage_c"), Sx + 26.0, Ty + 37.5);
	Put(TEXT("house_cottage_a"), Sx + 40.0, Ty + 36.5);
	Put(TEXT("inn_a"), Sx - 68.0, Ty + 34.0);
	Put(TEXT("prop_life_cart_hay"), Sx - 12.0, Ty + 22.0, 115.0f);
	Put(TEXT("prop_life_wagon_delivery"), Sx + 20.0, Ty + 20.0, 250.0f);
	Put(TEXT("prop_life_barrels"), Sx - 30.0, Ty + 13.0, 190.0f);
	Put(TEXT("prop_life_woodpile"), Sx + 33.0, Ty + 30.0, 180.0f);
	Put(TEXT("prop_life_water_trough"), Sx + 9.0, Ty + 25.0, 100.0f);
	Put(TEXT("prop_life_lamp_gas_a"), Sx - 2.0, Ty + 15.0);
	Put(TEXT("person_man_a"), Sx - 9.0, Ty + 21.0, 100.0f);
	Put(TEXT("person_woman_b"), Sx + 17.0, Ty + 27.0, 220.0f);
	Put(TEXT("animal_horse_a"), Sx + 23.5, Ty + 19.0, 250.0f);
	static const TCHAR* Trees[] = { TEXT("tree_oak_a"), TEXT("tree_lime_a"), TEXT("tree_beech_a"), TEXT("tree_oak_b"), TEXT("tree_birch_a") };
	for (int32 i = 0; i < 9; ++i)
	{
		FWbPlacement P;
		P.Asset = FName(Trees[i % 5]);
		P.Pos = FVector(Sx - 96.0 + 24.0 * i + 9.0 * U01(i, 31), Ty + 54.0 + 14.0 * U01(i, 32), -1e9);
		P.Bearing = 360.0f * U01(i, 33);
		P.Scale = 0.9f + 0.3f * U01(i, 34);
		P.Seed = Mix(1000u + i);
		Out.Add(P);
	}

	// The station as the game shows it, as the target image frames it, and close on what should carry detail.
	const TCHAR* Live = TEXT("at 0 cmd wb.Set wx.off 0\nat 0 cmd wb.Set wx.age -1\n");
	Shots += FString::Printf(TEXT("shot 10_station_game dur=1 look=%.1f,%.1f,%.1f dist=260 bearing=45 pitch=40 fov=15 blur=1.0\n%s"), Sx, Ty + 8.0, GroundZ + 2, Live);
	Shots += FString::Printf(TEXT("shot 11_station_game_clean dur=1 look=%.1f,%.1f,%.1f dist=260 bearing=45 pitch=40 fov=15 blur=1.0\nat 0 cmd wb.Set wx.off 1\n"), Sx, Ty + 8.0, GroundZ + 2);
	Shots += FString::Printf(TEXT("shot 12_station_mid dur=1 look=%.1f,%.1f,%.1f dist=120 bearing=45 pitch=36 fov=15 blur=0.8\n%s"), Sx + 2.0, Ty + 3.0, GroundZ + 2.5, Live);
	Shots += FString::Printf(TEXT("shot 13_station_mid_clean dur=1 look=%.1f,%.1f,%.1f dist=120 bearing=45 pitch=36 fov=15 blur=0.8\nat 0 cmd wb.Set wx.off 1\n"), Sx + 2.0, Ty + 3.0, GroundZ + 2.5);
	Shots += FString::Printf(TEXT("shot 14_station_keyart dur=1 look=%.1f,%.1f,%.1f dist=44 bearing=279 pitch=9 fov=30 blur=0.7\n%s"), Sx + 9.0, Ty + 2.2, GroundZ + 2.6, Live);
	Shots += FString::Printf(TEXT("shot 15_station_keyart_clean dur=1 look=%.1f,%.1f,%.1f dist=44 bearing=279 pitch=9 fov=30 blur=0.7\nat 0 cmd wb.Set wx.off 1\n"), Sx + 9.0, Ty + 2.2, GroundZ + 2.6);
	Shots += FString::Printf(TEXT("shot 16_station_sunlit dur=1 look=%.1f,%.1f,%.1f dist=58 bearing=62 pitch=15 fov=24 blur=0.7\n%s"), Sx + 6.0, Ty + 1.0, GroundZ + 2.4, Live);
	Shots += FString::Printf(TEXT("shot 17_goods_near dur=1 look=%.1f,%.1f,%.1f dist=34 bearing=40 pitch=24 fov=24 blur=0.6\n%s"), Sx - 62.0, Ty - 5.0, GroundZ + 1.8, Live);
	Shots += FString::Printf(TEXT("shot 18_street dur=1 look=%.1f,%.1f,%.1f dist=110 bearing=30 pitch=30 fov=15 blur=0.8\n%s"), Sx - 4.0, Ty + 36.0, GroundZ + 3.5, Live);
	Shots += FString::Printf(TEXT("shot 19_loco_12m dur=1 look=%.1f,%.1f,%.1f dist=12 bearing=20 pitch=18 fov=28 blur=0.5\n%s"), Sx + 10.5, Ty, GroundZ + 2.2, Live);
	UE_LOG(LogWb, Display, TEXT("LogWb: proof scene: %d placements"), Out.Num());
	return Out;
}
