#include "WbMapData.h"
#include "WbCommon.h"
#include "WbStandInMap.h"

TSharedRef<FWbMapData> FWbMapData::LoadStandIn()
{
	const wbstandin::Map Src = wbstandin::make_hollowbrook();
	TSharedRef<FWbMapData> Out = MakeShared<FWbMapData>();
	FWbMapData& M = *Out;
	M.W = Src.w;
	M.H = Src.h;
	M.Corner.Append(Src.corner.data(), int32(Src.corner.size()));
	M.Ground.Append(Src.ground.data(), int32(Src.ground.size()));
	M.GroundVar.Append(Src.ground_var.data(), int32(Src.ground_var.size()));
	M.WaterLevel.Append(Src.water_level.data(), int32(Src.water_level.size()));
	M.Flat.Append(Src.flat.data(), int32(Src.flat.size()));
	for (const wbstandin::Object& O : Src.objects)
	{
		FWbMapObject Obj;
		Obj.Asset = FName(UTF8_TO_TCHAR(O.id.c_str()));
		Obj.Pos = FVector2D(O.x, O.y);
		Obj.Bearing = O.bearing;
		Obj.Scale = O.scale;
		Obj.Seed = O.seed;
		Obj.FootW = O.w;
		Obj.FootH = O.h;
		M.Objects.Add(Obj);
	}
	M.BackCell = Src.back_cell_m;
	M.BackX = Src.back_origin_x_m;
	M.BackY = Src.back_origin_y_m;
	M.BackW = Src.back_w;
	M.BackH = Src.back_h;
	M.BackHeight.Reserve(int32(Src.back_height_dm.size()));
	for (int16_t Dm : Src.back_height_dm) { M.BackHeight.Add(Dm * 0.1f); }
	M.BackCover.Append(Src.back_cover.data(), int32(Src.back_cover.size()));
	M.Source = TEXT("stand-in (WaybillCore/WbStandInMap.cpp)");
	return Out;
}

TSharedRef<FWbMapData> FWbMapData::Load()
{
	// The simulation's map (content/maps/hollowbrook.wbmap through the core) plugs in here.
	TSharedRef<FWbMapData> Map = LoadStandIn();
	UE_LOG(LogWb, Display, TEXT("LogWb: map %dx%d tiles, %d objects, backdrop %dx%d at %d m, source: %s"),
		Map->W, Map->H, Map->Objects.Num(), Map->BackW, Map->BackH, Map->BackCell, *Map->Source);
	return Map;
}

TSharedRef<FWbMapData> FWbMapData::MakeFlat(int32 Tiles, int32 Level)
{
	TSharedRef<FWbMapData> Out = MakeShared<FWbMapData>();
	FWbMapData& M = *Out;
	M.W = M.H = Tiles;
	M.Corner.Init(int8(Level), (Tiles + 1) * (Tiles + 1));
	M.Ground.Init(uint8(EWbGround::Grass), Tiles * Tiles);
	M.GroundVar.Init(0, Tiles * Tiles);
	M.WaterLevel.Init(NoWater, Tiles * Tiles);
	M.Flat.Init(0, Tiles * Tiles);
	M.Source = TEXT("flat grass (gallery)");
	return Out;
}
