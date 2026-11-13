// The year as one number, and everything that follows from it.
#pragma once

#include "CoreMinimal.h"

/**
 * Season is a value in [0, 1): 0 late spring (the default look), 0.25 high summer, 0.5 autumn,
 * 0.75 deep winter, and round again. Nothing else in the presentation keeps seasonal state:
 * light, sky, haze, ground, crops, foliage and snow are all pure functions of this value,
 * evaluated here and published to the materials through the MPC_Season parameter collection.
 */
struct WAYBILL_API FWbSeasonState
{
	float Season = 0.0f;

	// Light and air
	float SunElevation = 35.0f;      // degrees above the horizon
	float SunBearing = 292.5f;       // compass bearing of the sun (292.5 = west-north-west: from the left of the north-east view)
	FLinearColor SunColor = FLinearColor::White;
	float SunLux = 10.0f;
	float SkyIntensity = 1.0f;
	FLinearColor SkyTint = FLinearColor::White;
	FLinearColor HazeColor = FLinearColor::White;
	float HazeDensity = 1.0f;        // multiplier on the tuned haze
	float Mist = 0.0f;               // 0 none .. 1 a layer of mist lying in the low ground by the river
	float CloudCover = -0.15f;       // the cloud material's coverage bias: its own default is -0.2; higher is cloudier
	float ExposureBias = 0.0f;       // stops, added to the fixed exposure
	float Saturation = 1.0f;

	// The living world (read by the shared season material function)
	float Snow = 0.0f;               // 0 none .. 1 every upward surface covered
	float Leaf = 1.0f;               // 1 full canopy .. 0 bare branches
	float Blossom = 0.0f;            // 1 = orchards and hedges in flower
	float Flowers = 0.0f;            // meadow flowers
	float GrassDry = 0.0f;           // 0 lush .. 1 straw
	float CropGrowth = 0.0f;         // 0 bare soil .. 1 standing crop
	float CropRipe = 0.0f;           // 0 green .. 1 ripe gold; after harvest CropGrowth falls
	float Stubble = 0.0f;            // 1 = cut fields lie as stubble; 0 = ploughed under
	float RapeBloom = 0.0f;          // rapeseed in yellow flower
	FLinearColor FoliageTint = FLinearColor::White;   // multiplies broadleaf foliage
	FLinearColor FoliageTint2 = FLinearColor::White;  // second autumn colour, mixed per tree
	FLinearColor GrassTint = FLinearColor::White;

	static FWbSeasonState Evaluate(float Season);
};
