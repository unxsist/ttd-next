// The meshes of step 1b (stations, depots, the new vehicles) by name: the art's when it is imported (FWbAssets finds it
// under /Game/Tiles), else a plain stand-in of the right size built here. Names and pivots by the contract
// (the notes of step 1b-assets): the half slabs st_plat_half_l/_r and st_plat_end_l/_r and the building st_building_l/_r
// (pivot the tile's centre on the formation, +X along the station, authored for the front half), depot_shed (the
// tile's centre on its floor, +X out of the doors), veh_tender_engine and veh_covered_van as the 1a vehicles. The
// furniture (fences, canopies, lamps, benches, boards) has no stand-in: it is not drawn until the art is there.
#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UWbGame;

namespace WbStandIns
{
	/** The mesh for a name: the art's, a 1b stand-in, or FWbAssets' own stand-in (1a names). */
	WAYBILL_API UStaticMesh* Mesh(UWbGame* Game, FName Name);
}
