// Weathering: the numbers every instance carries, the globals, and the proof scene.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbWeather.generated.h"

struct FWbPlacement;
struct FWbAssetInfo;
class UMaterialParameterCollection;

/**
 * What the weathering layer of the master materials (docs/art/weathering.md, Tools/Editor/wb_weather.py)
 * wants to know about one instance. -1 means "not set": the material then uses the asset's own
 * suggested age and the world's default damp and soot.
 */
struct WAYBILL_API FWbWeatherInstance
{
	float Age = -1.0f;      // 0 new .. 1 the oldest thing in the village
	float Damp = -1.0f;     // how wet the place is: algae, moss, the dark foot
	float Soot = -1.0f;     // how much smoke its sources have made
	float Seed = 0.0f;      // shifts every overlay: no two copies match
	// rail (site fit): where the ground or the water it stands in is, in metres above the instance's origin.
	// Below -500 = not set: the asset's own (WxGround). A bridge pier's origin is at the deck, and only
	// whoever places it knows how far below that the water stands: the wet band and the green start there.
	float Ground = -1000.0f;
	// The line is water (not dry ground): a dark wet band a hand or two above it, green at and under the surface.
	bool bInWater = false;
};

namespace WbWeather
{
	/**
	 * Per-instance custom data, one layout for every instanced mesh that uses the asset masters:
	 *   0 random 0..1, 1 shade, 2..6 the track bend (the railway's masters), 7 age, 8 damp, 9 soot, 10 seed,
	 *   11 the ground or water line above the origin (FWbWeatherInstance::Ground).
	 * A component with fewer floats is still weathered: the materials fall back to the defaults.
	 */
	constexpr int32 FirstFloat = 7;
	constexpr int32 NumFloats = 12;

	/**
	 * Something that stands on the map. Deterministic from where it stands, so it never changes
	 * between runs: its seed, an age drawn from its kind's range (a village has one freshly painted
	 * house and one that has not seen a brush in thirty years), damp (NearWater 0..1 raises it) and
	 * soot. Pieces that chain (track, platforms, walls, viaduct arches) share their numbers over
	 * a stretch, so a run of them weathers as one thing.
	 */
	WAYBILL_API FWbWeatherInstance ForPlaced(const FWbAssetInfo& Info, const FVector& MapPos, float NearWater = 0.0f);

	/**
	 * A vehicle. The hooks the simulation will drive: KmSinceCleaned raises the soot and dirt
	 * (0.1 fresh from the shed, about 0.6 after 400 km, towards 1), YearsSincePaint the age. Leave
	 * either below zero and the vehicle gets its kind's own (the express is the best kept engine,
	 * the goods wagons the worst), varied by VehicleKey.
	 */
	WAYBILL_API FWbWeatherInstance ForVehicle(const FWbAssetInfo& Info, uint32 VehicleKey, double KmSinceCleaned = -1.0, double YearsSincePaint = -1.0);

	/** Writes floats FirstFloat..NumFloats-1 of an instance's custom data (the array has NumFloats entries). */
	WAYBILL_API void Write(float* Custom, const FWbWeatherInstance& W);
	/** All NumFloats: the random and shade the masters already use, a straight track bend, and the weathering. */
	WAYBILL_API void Fill(float* Custom, float Random, float Shade, const FWbWeatherInstance& W);

	/**
	 * -wxscene: the engine's side of the proof in docs/art/review/weather: the same subjects the
	 * Blender proof shows, each on its own (express and tender, coach, station, cottage, terrace,
	 * track, viaduct), then a small station with trains, houses and clutter. The shot list visits
	 * them from the proof's far and near cameras, clean and at age 0.2, 0.5 and 0.9.
	 */
	WAYBILL_API TArray<FWbPlacement> ProofScene(FString& OutShotList, double GroundZ);
}

/**
 * Publishes the weathering globals (MPC_Weather) every frame from the look tuning and the season:
 *   wx.damp          added to every instance's damp (weather; snow and thaw add their own)
 *   wx.age_bias      added to every age
 *   wx.age, wx.soot  set to 0..1 to force every instance to that value (review runs); -1 = off
 *   wx.off           1 shows every asset clean (the "before" of a comparison)
 *   wx.detail        strength of the surface detail layer;  wx.lod_bias  mip bias of the overlays
 *   wx.moss_patch    how much the moss is thinned into patches (0 = the recipe as written: every rosette shows)
 *   wx.streak_vary   how much the streaks differ from ledge to ledge (0 = the recipe: one strip under every ledge)
 *   wx.near_break    strength of the finer break-up within a few metres of the camera
 *   wx.north         compass bearing moss and algae prefer (default 0)
 *   wx.gain_a        layer gains: tone and fade, wash and film, streaks, wear and rust
 *   wx.gain_b        layer gains: algae and moss, soot, dust and splash, wetness
 */
UCLASS()
class WAYBILL_API AWbWeather : public AActor
{
	GENERATED_BODY()

public:
	AWbWeather();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

private:
	void Publish();

	UPROPERTY() TObjectPtr<UMaterialParameterCollection> Collection;
};
