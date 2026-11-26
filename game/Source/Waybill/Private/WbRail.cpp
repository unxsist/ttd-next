#include "WbRail.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbStandIns.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTune.h"
#include "WbWorld.h"     // world-game: level crossings in the preview

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "UObject/UObjectIterator.h"

#include <algorithm>

namespace
{
	const TCHAR* PartMesh(wbg::PartKind K);

	/** The kit part for a part of wb::present: a ramp part takes the kit's ramp variant (_up rising along the part,
	 * _dn falling), whose sections stay level (the notes of step 1a-assets). */
	FString PartMeshName(const wbg::Part& P)
	{
		FString N = PartMesh(P.kind);
		const bool bRamp = FMath::Abs(P.z1 - P.z0) > 0.01f;
		const bool bHasVariant = P.kind == wbg::PartKind::CoreStraight || P.kind == wbg::PartKind::H0 || P.kind == wbg::PartKind::H45L || P.kind == wbg::PartKind::H45R;
		if (bRamp && bHasVariant) { N += P.z1 > P.z0 ? TEXT("_up") : TEXT("_dn"); }
		return N;
	}

	const TCHAR* PartMesh(wbg::PartKind K)
	{
		switch (K)
		{
		case wbg::PartKind::CoreStraight: return TEXT("track_core_straight");
		case wbg::PartKind::CoreDiag: return TEXT("track_core_diag");
		case wbg::PartKind::H0: return TEXT("track_h0");
		case wbg::PartKind::H45L: return TEXT("track_h45_l");
		case wbg::PartKind::H45R: return TEXT("track_h45_r");
		case wbg::PartKind::H90L: return TEXT("track_h90_l");
		case wbg::PartKind::H90R: return TEXT("track_h90_r");
		default: return TEXT("track_buffer");
		}
	}

	/** Unreal transform of something at map position (tiles, levels) heading MapYaw (degrees counter-clockwise from east). */
	FTransform At(double X, double Y, double Z, double MapYaw, double Pitch = 0.0, double ScaleX = 1.0)
	{
		return FTransform(FRotator(Pitch, Wb::YawFromMapDeg(MapYaw), 0.0), Wb::ToUE(X, Y, Z), FVector(ScaleX, 1.0, 1.0));
	}

	FVector2D Dir8Vec(int32 D) { const double A = FMath::DegreesToRadians(45.0 * D); return FVector2D(FMath::Cos(A), FMath::Sin(A)); }

	// The edge middles of a tile and the pieces' edges (W, E, S, N; WE, SN, SW, SE, NW, NE as from -> to).
	const FVector2D EdgeMid[4] = { FVector2D(0.0, 0.5), FVector2D(1.0, 0.5), FVector2D(0.5, 0.0), FVector2D(0.5, 1.0) };
	const int32 PieceFrom[6] = { 0, 2, 2, 2, 0, 1 };
	const int32 PieceTo[6] = { 1, 3, 0, 1, 3, 3 };
	const int32 EdgeCorners[4][2] = { { 0, 2 }, { 1, 3 }, { 0, 1 }, { 2, 3 } };

	const TCHAR* VehicleMesh(wbg::VehicleKind K)
	{
		switch (K)
		{
		case wbg::VehicleKind::TankEngine: return TEXT("veh_tank_engine");
		case wbg::VehicleKind::OpenWagon: return TEXT("veh_wagon_coal");
		case wbg::VehicleKind::TenderEngine: return TEXT("veh_tender_engine");
		case wbg::VehicleKind::CoveredVan: return TEXT("veh_covered_van");
		default: return TEXT("veh_coach");
		}
	}
}

AWbRail::AWbRail()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

double AWbRail::RailTopUU() { return FWbTune::Get().F(TEXT("rail.top_m"), 0.535f) * Wb::CmPerM; }

void AWbRail::Init(UWbGame* InGame)
{
	Game = InGame;
	UMaterialInterface* Ghost = Game->Assets().GhostMaterial();
	GhostMid = UMaterialInstanceDynamic::Create(Ghost, this);
	GhostMid->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("ghost.build"), FLinearColor(0.80f, 0.96f, 1.0f)));
	GhostMid->SetScalarParameterValue(TEXT("Opacity"), FWbTune::Get().F(TEXT("ghost.opacity"), 0.62f));
	RedMid = UMaterialInstanceDynamic::Create(Ghost, this);
	RedMid->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("ghost.refused"), FLinearColor(1.0f, 0.16f, 0.10f)));
	RedMid->SetScalarParameterValue(TEXT("Opacity"), 0.66f);
	// land adjusts (round 2): the land a build or the land tool would make reads as land, not as white paper: a fill in
	// a light earth tone, a cut a little darker, a thin clear edge round them (ghost.fill, ghost.cut, ghost.land_opacity)
	LandGhostMid = UMaterialInstanceDynamic::Create(Ghost, this);
	LandGhostMid->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("ghost.fill"), FLinearColor(0.62f, 0.50f, 0.32f)));
	LandGhostMid->SetScalarParameterValue(TEXT("Opacity"), FWbTune::Get().F(TEXT("ghost.land_opacity"), 0.55f));
	LandCutMid = UMaterialInstanceDynamic::Create(Ghost, this);
	LandCutMid->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("ghost.cut"), FLinearColor(0.06f, 0.04f, 0.02f)));
	LandCutMid->SetScalarParameterValue(TEXT("Opacity"), FWbTune::Get().F(TEXT("ghost.cut_opacity"), 0.72f));   // dark earth needs more cover to read darker than grass
	GhostLand = NewObject<UProceduralMeshComponent>(this);
	GhostLand->TranslucencySortPriority = -1;   // under the track's ghost
	GhostLand->SetupAttachment(RootComponent);
	GhostLand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GhostLand->SetCastShadow(false);
	GhostLand->RegisterComponent();
}

// ------------------------------------------------------------------------------------------------ parts

void AWbRail::AddTileParts(const wbg::Core& C, int32 X, int32 Y, uint8 PieceMask, TMap<FName, TArray<FTransform>>& Out)
{
	if (C.tile(X, Y).depot) { return; }   // a depot's track is drawn with its shed (AddTileDraw, bit 7)
	thread_local std::vector<wbg::Part> Parts;
	Parts.clear();
	C.tile_parts(X, Y, Parts);
	for (const wbg::Part& P : Parts)
	{
		if (!(PieceMask & (1 << P.piece))) { continue; }
		if (P.kind == wbg::PartKind::Buffer)
		{
			// wb::present puts the buffer at the edge middle, facing out; the kit's buffer takes the transform of the
			// half joint it caps, which starts a quarter tile back.
			const double A = FMath::DegreesToRadians(P.yaw_deg);
			Out.FindOrAdd(TEXT("track_buffer")).Add(At(P.x - 0.25 * FMath::Cos(A), P.y - 0.25 * FMath::Sin(A), P.z0, P.yaw_deg));
			continue;
		}
		Out.FindOrAdd(FName(*PartMeshName(P))).Add(At(P.x, P.y, P.z0, P.yaw_deg));
	}
}

namespace
{
	/** A small hash of a tile (and a few more numbers) for the furniture: drawing only, the same every run. */
	uint32 TileHash(int32 X, int32 Y, uint32 A = 0, uint32 B = 0)
	{
		uint32 H = uint32(X) * 0x8DA6B343u ^ uint32(Y) * 0xD8163841u ^ A * 0xCB1AB31Fu ^ B * 0x165667B1u;
		H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
		return H;
	}
}

void AWbRail::AddPlatformParts(const wbg::Core& C, int32 X, int32 Y, TArray<FWbPart>& Out)
{
	// the notes of step 1b-assets: four half slabs a tile, each at the tile's transform (the front half, +X along the
	// station) or that turned 180 degrees (the back half) with left and right swapped; end slabs where the row ends;
	// fences on outer sides (the end fence on an end slab); canopies by column, lamps and one middle part a half by hash; nameboards at
	// the ends of the first and last row; one building per row 0 run on its outer side at the (lower) middle tile, and
	// nothing else on that side of that tile.
	const wbg::PlatformView Pv = C.platform(X, Y);
	const double Axis = Pv.axis == 0 ? 0.0 : 90.0;
	// The row beside counts as a neighbour (an island platform, no fence) only at the same height.
	auto Beside = [&](bool bHi)
	{
		if (!(bHi ? Pv.side_hi : Pv.side_lo)) { return false; }
		const int32 D = bHi ? 1 : -1;
		const wbg::PlatformView N = C.platform(X + (Pv.axis == 1 ? D : 0), Y + (Pv.axis == 0 ? D : 0));
		return FMath::Abs(N.z - Pv.z) < 0.01f;
	};
	const bool bNeighbour[2] = { Beside(false), Beside(true) };   // lo, hi
	// Looking along +axis, left is +y (hi) for a W-E station and -x (lo) for an S-N one.
	const bool bLeftIsHi = Pv.axis == 0;
	const bool bBuilding = Pv.row == 0 && Pv.pos == (Pv.length - 1) / 2;   // the building stands on the lo side
	const bool bMiddle = !Pv.end_back && !Pv.end_front;
	// Canopies by the tile's column along the station (not per tile), so every row is covered at the same places and
	// the canopies of rows side by side meet over an island as one spine.
	// Only over the middle third of a row (1, 2, 1, 2, 3 tiles for rows of 3 to 7): the ends stay open, so trains and
	// what stands on the platforms can be seen and a station is not one big roof.
	int32 CanopyLen = Pv.length >= 3 ? FMath::Max(1, Pv.length / 3) : 0;
	if (CanopyLen > 0 && ((Pv.length - CanopyLen) % 2) != 0) { ++CanopyLen; }
	const int32 CanopyFrom = (Pv.length - CanopyLen) / 2;
	const bool bCanopyTile = bMiddle && CanopyLen > 0 && Pv.pos >= CanopyFrom && Pv.pos < CanopyFrom + CanopyLen;
	for (int32 Front = 0; Front < 2; ++Front)
	{
		const FTransform Xf = At(X + 0.5, Y + 0.5, Pv.z, Front ? Axis : Axis + 180.0);
		const bool bEnd = Front ? Pv.end_front : Pv.end_back;
		for (int32 Left = 0; Left < 2; ++Left)
		{
			const bool bHi = Left ? bLeftIsHi : !bLeftIsHi;
			const TCHAR* Side = (Front == Left) ? TEXT("l") : TEXT("r");
			auto Put = [&](const TCHAR* Part) { Out.Add({ FName(*FString::Printf(TEXT("%s_%s"), Part, Side)), Xf, 6 }); };
			if (bBuilding && !bHi)
			{
				// The building's side: level slabs under it (no ramp under its end walls), the building once.
				Put(TEXT("st_plat_half"));
				if (Front) { Put(TEXT("st_building")); }
				continue;
			}
			Put(bEnd ? TEXT("st_plat_end") : TEXT("st_plat_half"));
			const bool bOuter = !bNeighbour[bHi ? 1 : 0];
			if (bOuter) { Put(bEnd ? TEXT("st_fence_end") : TEXT("st_fence")); }
			const uint32 Hv = TileHash(X, Y, uint32(Front), uint32(bHi));
			if (!bEnd && bCanopyTile) { Put(TEXT("st_canopy")); }
			if (Hv % 2 == 0) { Put(TEXT("st_lamp")); }   // the lamp stands before the ramp (x < 5.3) on an end half too
			// One middle-of-platform part a half at most (they share one spot): on a middle half a bench (2 in 10),
			// flowers, a shelter, goods, luggage, posters or a clock (1 in 10 each) or nothing (2 in 10); on an end half a
			// water column, a bench or nothing (a third each).
			static const TCHAR* const Mid[10] = { TEXT("st_bench"), TEXT("st_bench"), TEXT("st_mid_flowers"), TEXT("st_mid_shelter"), TEXT("st_mid_goods"),
				TEXT("st_mid_luggage"), TEXT("st_mid_posters"), TEXT("st_mid_clock"), nullptr, nullptr };
			const uint32 M = (Hv >> 3) % 10;
			const TCHAR* Extra = bEnd ? (M % 3 == 0 ? TEXT("st_mid_water") : M % 3 == 1 ? TEXT("st_bench") : nullptr) : Mid[M];
			if (Extra) { Put(Extra); }
			if ((Pv.row == 0 || Pv.row == Pv.rows - 1) && bEnd && bOuter) { Put(TEXT("st_board")); }
		}
	}
}

uint8 AWbRail::AddTileDraw(const wbg::Core& C, int32 X, int32 Y, uint8 Mask, TArray<FWbPart>& Out)
{
	const wbg::Tile T = C.tile(X, Y);
	uint8 Bits = T.pieces & 0x3F;
	if ((Bits & Mask) && !T.depot)
	{
		// Per piece, so each part knows its bit (a joint belongs to the piece it continues).
		thread_local std::vector<wbg::Part> Parts;
		Parts.clear();
		C.tile_parts(X, Y, Parts);
		for (const wbg::Part& P : Parts)
		{
			if (!(Mask & Bits & (1 << P.piece))) { continue; }
			FWbPart Pt;
			Pt.Bit = P.piece;
			if (P.kind == wbg::PartKind::Buffer)
			{
				const double A = FMath::DegreesToRadians(P.yaw_deg);
				Pt.Mesh = TEXT("track_buffer");
				Pt.Xf = At(P.x - 0.25 * FMath::Cos(A), P.y - 0.25 * FMath::Sin(A), P.z0, P.yaw_deg);
			}
			else { Pt.Mesh = FName(*PartMeshName(P)); Pt.Xf = At(P.x, P.y, P.z0, P.yaw_deg); }
			Out.Add(Pt);
		}
	}
	// 1b: a platform (bit 6) and its place in the station; a depot (bit 7). The art by the contract of
	// the notes of step 1b-assets (WbStandIns.h draws stand-ins of the same names until it is imported).
	if (T.station)
	{
		Bits |= 0x40;
		if (Mask & 0x40) { AddPlatformParts(C, X, Y, Out); }
	}
	if (T.depot)
	{
		Bits |= 0x80;
		if (Mask & 0x80)
		{
			// The shed with its doors to the exit, and one core straight from the tile's centre to the exit edge (the
			// shed has its own rails inside): the same transform, both pivots at the centre on the formation.
			const wbg::DepotView Dv = C.depot_view(T.depot);
			const FTransform Xf = At(X + 0.5, Y + 0.5, Dv.z, Dv.yaw_deg);
			Out.Add({ FName(TEXT("depot_shed")), Xf, 7 });
			Out.Add({ FName(TEXT("track_core_straight")), Xf, 7 });
		}
	}
	return Bits;
}

void AWbRail::AddPlainPiece(const wbg::Core& C, int32 X, int32 Y, uint8 Piece, TMap<FName, TArray<FTransform>>& Out)
{
	if (Piece >= 6) { return; }
	const int32 Pt[4] = { C.point(X, Y), C.point(X + 1, Y), C.point(X, Y + 1), C.point(X + 1, Y + 1) };
	auto EdgeH = [&](int32 E) { return FMath::Max(Pt[EdgeCorners[E][0]], Pt[EdgeCorners[E][1]]); };
	const FVector2D A = FVector2D(X, Y) + EdgeMid[PieceFrom[Piece]], B = FVector2D(X, Y) + EdgeMid[PieceTo[Piece]];
	const double Za = EdgeH(PieceFrom[Piece]), Zb = EdgeH(PieceTo[Piece]);
	const double Len = FVector2D::Distance(A, B);
	const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(B.Y - A.Y, B.X - A.X));
	const double Pitch = FMath::RadiansToDegrees(FMath::Atan2((Zb - Za) * Wb::LevelUU, Len * Wb::TileUU));
	// One straight half joint (a quarter tile long) stretched over the whole line.
	Out.FindOrAdd(TEXT("track_h0")).Add(At(A.X, A.Y, Za, Yaw, Pitch, (Len / 0.25) / FMath::Cos(FMath::DegreesToRadians(Pitch))));
}

void AWbRail::AddBridge(const wbg::Core& C, const wbg::BridgeView& B, TMap<FName, TArray<FTransform>>& Out)
{
	// the notes of step 1a-assets: a deck at the start edge of every span tile; piers at every edge between two span tiles,
	// stacked from the edge's lower corner up, the capped module at D - 1; each head at its outer edge middle.
	const double Yaw = B.axis == 0 ? 0.0 : 90.0;
	const int32 D = FMath::RoundToInt32(B.deck_z);
	if (B.kind == 1 || B.kind == 2)
	{
		// step 4a: the concrete viaduct (kind 2) is drawn as the brick one, in the art's bridge_concrete_* (slim piers)
		const TCHAR* Pre = B.kind == 2 ? TEXT("bridge_concrete") : TEXT("bridge_viaduct");
		auto Nm = [Pre](const TCHAR* Part) { return FName(*FString::Printf(TEXT("%s_%s"), Pre, Part)); };
		// step 3: the brick viaduct (art-age2's bridge_viaduct_*): an arched brick span on every tile between the heads,
		// a brick pier where the core says the ground is open (viaduct_piers: never over track, a road or a mouth),
		// stacked from the ground up to the capped module at D - 1, at the tile's start edge as the girder's; brick heads
		TSet<FIntPoint> Piers;
		for (const std::pair<int32_t, int32_t>& T : B.piers) { Piers.Add(FIntPoint(T.first, T.second)); }
		for (int32 i = 0; i < int32(B.span.size()); ++i)
		{
			const wbg::BridgeSpanView& S = B.span[i];
			const FVector2D Start = B.axis == 0 ? FVector2D(S.x, S.y + 0.5) : FVector2D(S.x + 0.5, S.y);
			// (s3-art-e: a span carries a slim middle pier; where the core leaves no pier, track or a road below, the open
			// span: one wide arch)
			const bool bPier = Piers.Contains(FIntPoint(S.x, S.y));
			Out.FindOrAdd(bPier || B.kind == 2 ? Nm(TEXT("span")) : Nm(TEXT("span_open"))).Add(At(Start.X, Start.Y, B.deck_z, Yaw));
			if (i == 0 || !bPier) { continue; }
			const int32 G = B.axis == 0 ? FMath::Min(C.point(S.x, S.y), C.point(S.x, S.y + 1)) : FMath::Min(C.point(S.x, S.y), C.point(S.x + 1, S.y));
			for (int32 k = G; k <= D - 2; ++k) { Out.FindOrAdd(Nm(TEXT("pier"))).Add(At(Start.X, Start.Y, k, Yaw)); }
			Out.FindOrAdd(Nm(TEXT("pier_top"))).Add(At(Start.X, Start.Y, D - 1, Yaw));
		}
		for (const wbg::BridgeHeadView& Hd : B.heads)
		{
			const FVector2D Dv = Dir8Vec(Hd.toward_span);
			const FVector2D Outer = FVector2D(Hd.x + 0.5, Hd.y + 0.5) - Dv * 0.5;
			Out.FindOrAdd(Hd.ramp ? Nm(TEXT("head_ramp")) : Nm(TEXT("head_level"))).Add(At(Outer.X, Outer.Y, Hd.ramp ? Hd.z_outer : B.deck_z, 45.0 * Hd.toward_span));
		}
		return;
	}
	for (int32 i = 0; i < int32(B.span.size()); ++i)
	{
		const wbg::BridgeSpanView& S = B.span[i];
		const FVector2D Start = B.axis == 0 ? FVector2D(S.x, S.y + 0.5) : FVector2D(S.x + 0.5, S.y);
		Out.FindOrAdd(TEXT("bridge_deck")).Add(At(Start.X, Start.Y, B.deck_z, Yaw));
		if (i == 0) { continue; }
		const int32 G = B.axis == 0 ? FMath::Min(C.point(S.x, S.y), C.point(S.x, S.y + 1)) : FMath::Min(C.point(S.x, S.y), C.point(S.x + 1, S.y));
		for (int32 k = G; k <= D - 2; ++k) { Out.FindOrAdd(TEXT("bridge_pier")).Add(At(Start.X, Start.Y, k, Yaw)); }
		Out.FindOrAdd(TEXT("bridge_pier_top")).Add(At(Start.X, Start.Y, D - 1, Yaw));
	}
	for (const wbg::BridgeHeadView& Hd : B.heads)
	{
		const FVector2D Dv = Dir8Vec(Hd.toward_span);
		const FVector2D Outer = FVector2D(Hd.x + 0.5, Hd.y + 0.5) - Dv * 0.5;
		Out.FindOrAdd(Hd.ramp ? TEXT("bridge_head_ramp") : TEXT("bridge_head_level")).Add(At(Outer.X, Outer.Y, Hd.ramp ? Hd.z_outer : B.deck_z, 45.0 * Hd.toward_span));
	}
}

void AWbRail::AddTunnel(const wbg::TunnelView& T, TMap<FName, TArray<FTransform>>& Out)
{
	// The kit's portal is the whole mouth tile: pivot at the low edge middle at the track's height, +X into the hill.
	for (const wbg::TunnelPortalView& P : T.portals)
	{
		const FVector2D Low = FVector2D(P.x + 0.5, P.y + 0.5) + Dir8Vec(P.facing) * 0.5;
		Out.FindOrAdd(TEXT("tunnel_portal")).Add(At(Low.X, Low.Y, P.z, 45.0 * ((P.facing + 4) & 7)));
	}
}

// ------------------------------------------------------------------------------------------------ building the components

void AWbRail::Fill(TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Set, const TMap<FName, TArray<FTransform>>& Batches, UMaterialInterface* Override, bool bShadow)
{
	for (auto& KV : Set) { if (KV.Value) { KV.Value->ClearInstances(); } }
	for (const auto& KV : Batches)
	{
		TObjectPtr<UInstancedStaticMeshComponent>& Comp = Set.FindOrAdd(KV.Key);
		if (!Comp)
		{
			Comp = NewObject<UInstancedStaticMeshComponent>(this);
			Comp->SetupAttachment(RootComponent);
			Comp->SetStaticMesh(WbStandIns::Mesh(Game, KV.Key));
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetCastShadow(bShadow);
			if (Override)
			{
				// A preview draws translucent: Nanite meshes cannot, so the ghost uses the mesh's ordinary LODs.
				Comp->bDisallowNanite = true;
				for (int32 i = 0; i < FMath::Max(1, Comp->GetNumMaterials()); ++i) { Comp->SetMaterial(i, Override); }
				Comp->SetTranslucentSortPriority(10);
			}
			Comp->RegisterComponent();
			AllComponents.Add(Comp);
		}
		Comp->AddInstances(KV.Value, false, false, false);
	}
}

void AWbRail::RebuildAll()
{
	W = Game->Core().width();
	H = Game->Core().height();
	ChunksX = (W + Chunk - 1) / Chunk;
	ChunksY = (H + Chunk - 1) / Chunk;
	for (auto& Set : ChunkSets) { for (auto& KV : Set) { if (KV.Value) { KV.Value->ClearInstances(); } } }
	ChunkSets.SetNum(ChunksX * ChunksY);
	for (int32 Cy = 0; Cy < ChunksY; ++Cy) { for (int32 Cx = 0; Cx < ChunksX; ++Cx) { BuildChunk(Cx, Cy); } }
	RebuildStructures();
	ClearPreview();
}

void AWbRail::Rebuild(const TArray<FIntPoint>& Tiles)
{
	TSet<int32> Set;
	for (const FIntPoint& T : Tiles)
	{
		if (T.X < 0 || T.Y < 0 || T.X >= W || T.Y >= H) { continue; }
		Set.Add((T.Y / Chunk) * ChunksX + T.X / Chunk);
	}
	for (int32 C : Set) { BuildChunk(C % ChunksX, C / ChunksX); }
}

void AWbRail::BuildChunk(int32 Cx, int32 Cy)
{
	TMap<FName, TArray<FTransform>> B;
	TArray<FWbPart> Parts;
	const int32 X0 = Cx * Chunk, Y0 = Cy * Chunk, X1 = FMath::Min(X0 + Chunk, W), Y1 = FMath::Min(Y0 + Chunk, H);
	for (int32 Y = Y0; Y < Y1; ++Y)
	{
		for (int32 X = X0; X < X1; ++X)
		{
			Parts.Reset();
			// What the build animation is drawing just now stays out of the chunk until it has settled.
			AddTileDraw(Game->Core(), X, Y, uint8(~HiddenBits.FindRef(FIntPoint(X, Y))), Parts);
			for (const FWbPart& P : Parts) { B.FindOrAdd(P.Mesh).Add(P.Xf); }
		}
	}
	Fill(ChunkSets[Cy * ChunksX + Cx], B, nullptr, true);
}

void AWbRail::RebuildStructures()
{
	TMap<FName, TArray<FTransform>> B;
	for (const wbg::Bridge& Br : Game->Core().bridges()) { if (!HiddenBridges.Contains(Br.id)) { AddBridge(Game->Core(), Game->Core().bridge_view(Br.id), B); } }
	for (const wbg::Tunnel& Tn : Game->Core().tunnels()) { if (!HiddenTunnels.Contains(Tn.id)) { AddTunnel(Game->Core().tunnel_view(Tn.id), B); } }
	Fill(StructureSet, B, nullptr, true);
}

// ------------------------------------------------------------------------------------------------ the preview

void AWbRail::ClearPreview()
{
	for (auto& KV : GhostSet) { if (KV.Value) { KV.Value->ClearInstances(); } }
	for (auto& KV : RedSet) { if (KV.Value) { KV.Value->ClearInstances(); } }
	if (GhostLand) { GhostLand->ClearAllMeshSections(); }
	HideTrees(TSet<FIntPoint>());
}

void AWbRail::HideTrees(const TSet<FIntPoint>& Tiles)
{
	if (Tiles.Num() == TreeTiles.Num() && Tiles.Includes(TreeTiles)) { return; }
	// Put back what the last preview hid, unless the land has redrawn those instances since (then they are new).
	TSet<UInstancedStaticMeshComponent*> Dirty;
	for (const FHiddenTree& Hd : HiddenTrees)
	{
		UInstancedStaticMeshComponent* C = Hd.Comp.Get();
		if (!C || Hd.Index >= C->GetInstanceCount()) { continue; }
		FTransform Now;
		C->GetInstanceTransform(Hd.Index, Now, true);
		if (Now.GetScale3D().GetMax() > 0.002) { continue; }
		C->UpdateInstanceTransform(Hd.Index, Hd.Was, true, false, true);
		Dirty.Add(C);
	}
	HiddenTrees.Reset();
	TreeTiles = Tiles;
	if (Tiles.Num() > 0)
	{
		FBox Box(ForceInit);
		for (const FIntPoint& T : Tiles) { Box += Wb::ToUE(T.X, T.Y, -1000.0); Box += Wb::ToUE(T.X + 1, T.Y + 1, 1000.0); }
		for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
		{
			UInstancedStaticMeshComponent* C = *It;
			if (!IsValid(C) || C->GetWorld() != GetWorld() || C->GetOwner() == this || !C->GetStaticMesh()) { continue; }
			const FString N = C->GetStaticMesh()->GetName();
			if (!N.Contains(TEXT("tree")) && !N.Contains(TEXT("bush")) && !N.Contains(TEXT("rock")) && !N.Contains(TEXT("stook")) && !N.Contains(TEXT("haystack"))) { continue; }     // rock: world-game; stook, haystack: night-fields
			if (!C->Bounds.GetBox().Intersect(Box)) { continue; }
			for (int32 i = 0; i < C->GetInstanceCount(); ++i)
			{
				FTransform X;
				C->GetInstanceTransform(i, X, true);
				const FVector M = Wb::ToMap(X.GetLocation());
				if (!Tiles.Contains(FIntPoint(FMath::FloorToInt32(M.X), FMath::FloorToInt32(M.Y)))) { continue; }
				HiddenTrees.Add({ C, i, X });
				FTransform Gone = X;
				Gone.SetScale3D(FVector(0.001));
				C->UpdateInstanceTransform(i, Gone, true, false, true);
				Dirty.Add(C);
			}
		}
	}
	for (UInstancedStaticMeshComponent* C : Dirty) { C->MarkRenderStateDirty(); }
}

void AWbRail::ShowPreview(const wbg::Core& Real, const wbg::Core& Ghost, const wbg::Result& R, const TArray<wbg::PieceRef>& ExtraRed)
{
	TMap<FName, TArray<FTransform>> G, Red;
	// What it adds, drawn from the state it would make (joints and all).
	TMap<FIntPoint, uint8> Added, Removed;
	for (const wbg::PieceRef& P : R.pieces_added) { Added.FindOrAdd(FIntPoint(P.x, P.y)) |= uint8(1 << P.piece); }
	for (const auto& KV : Added) { AddTileParts(Ghost, KV.Key.X, KV.Key.Y, KV.Value, G); }
	for (const wbg::Bridge& B : R.bridges_added) { AddBridge(Ghost, Ghost.bridge_view(B.id), G); }
	for (const wbg::Tunnel& T : R.tunnels_added) { AddTunnel(Ghost.tunnel_view(T.id), G); }
	AWbWorld::AddPreview(Ghost, R, G);     // world-game: a track over a road shows its level crossing
	if (R.trains_added.size() > 0)
	{
		for (const wbg::Train& T : Ghost.trains())
		{
			if (std::find(R.trains_added.begin(), R.trains_added.end(), T.id) == R.trains_added.end()) { continue; }
			for (const wbg::Vehicle& V : T.vehicles)
			{
				FTransform X = At(V.x, V.y, V.z, V.yaw_deg, V.pitch_deg);
				X.AddToTranslation(FVector(0, 0, RailTopUU()));
				G.FindOrAdd(VehicleMesh(V.kind)).Add(X);
			}
		}
	}
	for (const wbg::PieceRef& P : R.pieces_removed) { Removed.FindOrAdd(FIntPoint(P.x, P.y)) |= uint8(1 << P.piece); }
	// 1b: platforms and depots it would build (with their tiles' track), from the state it would make.
	for (const wbg::PieceRef& P : R.platforms_added)
	{
		TArray<FWbPart> Parts;
		AddTileDraw(Ghost, P.x, P.y, uint8(~Added.FindRef(FIntPoint(P.x, P.y))), Parts);
		for (const FWbPart& Pt : Parts) { G.FindOrAdd(Pt.Mesh).Add(Pt.Xf); }
	}
	for (const wbg::DepotView& Dv : R.depots_added)
	{
		TArray<FWbPart> Parts;
		AddTileDraw(Ghost, Dv.x, Dv.y, uint8(~Added.FindRef(FIntPoint(Dv.x, Dv.y))), Parts);
		for (const FWbPart& Pt : Parts) { G.FindOrAdd(Pt.Mesh).Add(Pt.Xf); }
	}
	for (const wbg::PieceRef& P : R.platforms_removed)
	{
		TArray<FWbPart> Parts;
		AddTileDraw(Real, P.x, P.y, uint8(~Removed.FindRef(FIntPoint(P.x, P.y))), Parts);
		for (const FWbPart& Pt : Parts) { Red.FindOrAdd(Pt.Mesh).Add(Pt.Xf); }
	}
	for (const wbg::DepotView& Dv : R.depots_removed)
	{
		TArray<FWbPart> Parts;
		AddTileDraw(Real, Dv.x, Dv.y, uint8(~Removed.FindRef(FIntPoint(Dv.x, Dv.y))), Parts);
		for (const FWbPart& Pt : Parts) { Red.FindOrAdd(Pt.Mesh).Add(Pt.Xf); }
	}
	// What it removes, and what cannot be built, in red.
	for (const auto& KV : Removed) { AddTileParts(Real, KV.Key.X, KV.Key.Y, KV.Value, Red); }
	for (const wbg::Bridge& B : R.bridges_removed) { AddBridge(Real, Real.bridge_view(B.id), Red); }
	for (const wbg::Tunnel& T : R.tunnels_removed) { AddTunnel(Real.tunnel_view(T.id), Red); }
	if (R.trains_removed.size() > 0)
	{
		for (const wbg::Train& T : Real.trains())
		{
			if (std::find(R.trains_removed.begin(), R.trains_removed.end(), T.id) == R.trains_removed.end()) { continue; }
			for (const wbg::Vehicle& V : T.vehicles)
			{
				FTransform X = At(V.x, V.y, V.z, V.yaw_deg, V.pitch_deg, 1.04);
				X.AddToTranslation(FVector(0, 0, RailTopUU()));
				Red.FindOrAdd(VehicleMesh(V.kind)).Add(X);
			}
		}
	}
	for (const wbg::PieceRef& P : R.pieces_refused) { AddPlainPiece(Real, P.x, P.y, P.piece, Red); }
	for (const wbg::PieceRef& P : ExtraRed) { AddPlainPiece(Real, P.x, P.y, P.piece, Red); }
	// land adjusts (round 2): in a cut the new track lies below the land as it is now; lift its ghost onto the land so it
	// shows on top of the cut's ghost (bilinear in the cut's depth)
	if (R.points_moved.size() > 0)
	{
		TSet<FIntPoint> Moved;
		for (const wbg::PointMove& P : R.points_moved) { for (int32 dy = -1; dy <= 0; ++dy) { for (int32 dx = -1; dx <= 0; ++dx) { Moved.Add(FIntPoint(P.x + dx, P.y + dy)); } } }
		for (auto& KV : G)
		{
			for (FTransform& X : KV.Value)
			{
				const FVector M = Wb::ToMap(X.GetLocation());
				const FIntPoint T(FMath::FloorToInt32(M.X), FMath::FloorToInt32(M.Y));
				if (!Moved.Contains(T) || T.X < 0 || T.Y < 0 || T.X >= W || T.Y >= H) { continue; }
				const double U = FMath::Clamp(M.X - T.X, 0.0, 1.0), V = FMath::Clamp(M.Y - T.Y, 0.0, 1.0);
				double D[4];
				const FIntPoint Pt[4] = { T, T + FIntPoint(1, 0), T + FIntPoint(0, 1), T + FIntPoint(1, 1) };
				for (int32 k = 0; k < 4; ++k) { D[k] = FMath::Max(0, Real.point(Pt[k].X, Pt[k].Y) - Ghost.point(Pt[k].X, Pt[k].Y)); }
				const double Depth = FMath::Lerp(FMath::Lerp(D[0], D[1], U), FMath::Lerp(D[2], D[3], U), V);
				if (Depth > 0.0) { X.AddToTranslation(FVector(0, 0, Depth * Wb::LevelUU + 15.0)); }
			}
		}
	}
	Fill(GhostSet, G, GhostMid, false);
	Fill(RedSet, Red, RedMid, false);

	// Land: the surface it would make over the tiles that change, a little above the land.
	// land adjusts (round 2): drawn at the higher of the land now and the land to be, so a cut shows on the hill it cuts
	// and a fill on the land it raises; each triangle a fill (light earth) or a cut (darker), a thin clear edge round the
	// tiles that change, and the track's own ghost lifted onto a cut so it stays on top.
	GhostLand->ClearAllMeshSections();
	if (R.points_moved.size() > 0 || R.points_refused.size() > 0 || R.tiles_refused.size() > 0)
	{
		TSet<FIntPoint> Tiles;
		for (const wbg::PointMove& P : R.points_moved) { for (int32 dy = -1; dy <= 0; ++dy) { for (int32 dx = -1; dx <= 0; ++dx) { Tiles.Add(FIntPoint(P.x + dx, P.y + dy)); } } }
		TSet<FIntPoint> RedTiles;
		for (const wbg::PointRefusal& P : R.points_refused) { for (int32 dy = -1; dy <= 0; ++dy) { for (int32 dx = -1; dx <= 0; ++dx) { RedTiles.Add(FIntPoint(P.x + dx, P.y + dy)); } } }
		for (const wbg::TileRef& T : R.tiles_refused) { RedTiles.Add(FIntPoint(T.x, T.y)); }
		struct FSurf { TArray<FVector> Pos; TArray<int32> Idx; TArray<FVector> Nrm; TArray<FVector2D> Uv; TArray<FColor> Col; };
		FSurf FillS, CutS, EdgeS, RedS;
		TArray<FProcMeshTangent> Tan;
		auto Tri = [](FSurf& S, const FVector& A, FVector B, FVector Cc)
		{
			if (FVector::CrossProduct(B - A, Cc - A).Z > 0.0) { Swap(B, Cc); }
			const int32 Base = S.Pos.Num();
			S.Pos.Append({ A, B, Cc });
			const FVector N = -FVector::CrossProduct(B - A, Cc - A).GetSafeNormal();
			S.Nrm.Append({ N, N, N });
			S.Uv.Append({ FVector2D(0, 0), FVector2D(1, 0), FVector2D(0, 1) });
			S.Col.Append({ FColor::White, FColor::White, FColor::White });
			S.Idx.Append({ Base, Base + 1, Base + 2 });
		};
		const double Lift = FWbTune::Get().F(TEXT("ghost.land_lift_cm"), 12.0f);
		auto Corners = [&](const wbg::Core& C, const FIntPoint& T, int32 Out[4]) { Out[0] = C.point(T.X, T.Y); Out[1] = C.point(T.X + 1, T.Y); Out[2] = C.point(T.X, T.Y + 1); Out[3] = C.point(T.X + 1, T.Y + 1); };
		auto Fold = [](const int32 h[4]) { const int32 A = FMath::Abs(h[0] - h[3]), B = FMath::Abs(h[1] - h[2]); return A != B ? A < B : h[0] + h[3] >= h[1] + h[2]; };
		for (const FIntPoint& T : Tiles)
		{
			if (T.X < 0 || T.Y < 0 || T.X >= W || T.Y >= H) { continue; }
			int32 Old[4], New[4], Top[4], Dz[4];
			Corners(Real, T, Old);
			Corners(Ghost, T, New);
			for (int32 k = 0; k < 4; ++k) { Top[k] = FMath::Max(Old[k], New[k]); Dz[k] = New[k] - Old[k]; }
			const FVector P[4] = { Wb::ToUE(T.X, T.Y, Top[0]) + FVector(0, 0, Lift), Wb::ToUE(T.X + 1, T.Y, Top[1]) + FVector(0, 0, Lift),
				Wb::ToUE(T.X, T.Y + 1, Top[2]) + FVector(0, 0, Lift), Wb::ToUE(T.X + 1, T.Y + 1, Top[3]) + FVector(0, 0, Lift) };
			auto Put = [&](int32 a, int32 b, int32 c)
			{
				const int32 Sum = Dz[a] + Dz[b] + Dz[c];
				if (Sum == 0 && Dz[a] == 0 && Dz[b] == 0 && Dz[c] == 0) { return; }   // this half does not change
				Tri(Sum >= 0 ? FillS : CutS, P[a], P[b], P[c]);
			};
			if (Fold(Top)) { Put(0, 1, 3); Put(0, 3, 2); } else { Put(0, 1, 2); Put(1, 3, 2); }
			// the edge: a thin band along each side whose neighbour does not change
			static const int32 Side[4][2] = { { 0, 2 }, { 1, 3 }, { 0, 1 }, { 2, 3 } };   // W, E, S, N
			static const FIntPoint Across[4] = { FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1) };
			const double Half = FWbTune::Get().F(TEXT("ghost.land_edge_cm"), 7.0f);
			for (int32 e = 0; e < 4; ++e)
			{
				if (Tiles.Contains(T + Across[e])) { continue; }
				const FVector A = P[Side[e][0]] + FVector(0, 0, 3.0), B = P[Side[e][1]] + FVector(0, 0, 3.0);
				const FVector S = FVector::CrossProduct((B - A).GetSafeNormal(), FVector::UpVector).GetSafeNormal() * Half;
				Tri(EdgeS, A - S, B - S, B + S);
				Tri(EdgeS, A - S, B + S, A + S);
			}
		}
		// refused corners and tiles, red on the land as it is
		for (const FIntPoint& T : RedTiles)
		{
			if (T.X < 0 || T.Y < 0 || T.X >= W || T.Y >= H) { continue; }
			int32 h[4];
			Corners(Real, T, h);
			const FVector P[4] = { Wb::ToUE(T.X, T.Y, h[0]) + FVector(0, 0, 30.0), Wb::ToUE(T.X + 1, T.Y, h[1]) + FVector(0, 0, 30.0),
				Wb::ToUE(T.X, T.Y + 1, h[2]) + FVector(0, 0, 30.0), Wb::ToUE(T.X + 1, T.Y + 1, h[3]) + FVector(0, 0, 30.0) };
			if (Fold(h)) { Tri(RedS, P[0], P[1], P[3]); Tri(RedS, P[0], P[3], P[2]); } else { Tri(RedS, P[0], P[1], P[2]); Tri(RedS, P[1], P[3], P[2]); }
		}
		auto Emit = [&](FSurf& S, int32 Section, UMaterialInterface* Mat)
		{
			if (S.Idx.Num() == 0) { return; }
			GhostLand->CreateMeshSection(Section, S.Pos, S.Idx, S.Nrm, S.Uv, S.Col, Tan, false);
			GhostLand->SetMaterial(Section, Mat);
		};
		if (bLandTint) { Emit(FillS, 0, LandGhostMid); }
		Emit(RedS, 1, RedMid);
		if (bLandTint) { Emit(CutS, 2, LandCutMid); Emit(EdgeS, 3, GhostMid); }
	}
	// The trees it would clear make way at once, so the ghost reads clearly over a wood.
	TSet<FIntPoint> Cleared;
	for (const wbg::TileRef& T : R.trees_cleared) { Cleared.Add(FIntPoint(T.x, T.y)); }
	for (const wbg::TileRef& T : R.rocks_cleared) { Cleared.Add(FIntPoint(T.x, T.y)); }     // world-game
	for (const wbg::TileRef& T : R.fields_cleared) { Cleared.Add(FIntPoint(T.x, T.y)); }    // night-fields
	HideTrees(Cleared);
}
