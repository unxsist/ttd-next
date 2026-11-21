// The meshes of step 1b (stations, depots, the new vehicles) by name: the art's when it is imported (FWbAssets finds it
// under /Game/Tiles), else a plain stand-in of the right size built here. The art helper's meshes drop in by name
// (the notes of step 1b-assets): station_platform, station_platform_end, station_building, station_canopy, depot_shed,
// veh_tender_engine, veh_wagon_van. Pivots: a platform tile's middle on the track formation, +X along the station
// (the _end variant: +X towards the open end); the depot's middle on its floor, +X out of the doors; vehicles as 1a.
#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UWbGame;

namespace WbStandIns
{
	/** The mesh for a name: the art's, a 1b stand-in, or FWbAssets' own stand-in (1a names). */
	WAYBILL_API UStaticMesh* Mesh(UWbGame* Game, FName Name);
}
