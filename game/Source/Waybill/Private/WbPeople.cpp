#include "WbPeople.h"
#include "WbAssets.h"
#include "WbCamera.h"
#include "WbChain.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbTownLife.h"
#include "WbTune.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"

namespace
{
	TWeakObjectPtr<AWbPeople> GPeople;
	constexpr float M = 1.0f / 16.0f;      // one metre in tiles

	// art/blender/tiles/life.py: people (0..10), carts and the rider (11..13), animals (14..16)
	const TCHAR* GMeshes[] = { TEXT("lf_man_a"), TEXT("lf_man_b"), TEXT("lf_man_c"), TEXT("lf_man_d"), TEXT("lf_man_e"), TEXT("lf_woman_a"), TEXT("lf_woman_b"),
		TEXT("lf_woman_c"), TEXT("lf_woman_d"), TEXT("lf_child_a"), TEXT("lf_child_b"), TEXT("lf_cart_goods"), TEXT("lf_cart_hay"), TEXT("lf_rider"),
		TEXT("lf_cow_a"), TEXT("lf_cow_b"), TEXT("lf_sheep_a"),
		TEXT("car_1955_a"), TEXT("car_1955_b"), TEXT("car_1955_c"), TEXT("bus_1955"), TEXT("van_1955"), TEXT("car_1955_d"),
		// step 4a: the people of the 1950s (s4a-art-c, the lf_human rig), who walk the streets from the third age
		TEXT("lf_1955_man_a"), TEXT("lf_1955_man_b"), TEXT("lf_1955_man_c"), TEXT("lf_1955_man_d"), TEXT("lf_1955_man_e"), TEXT("lf_1955_woman_a"), TEXT("lf_1955_woman_b"),
		TEXT("lf_1955_woman_c"), TEXT("lf_1955_woman_d"), TEXT("lf_1955_child_a"), TEXT("lf_1955_child_b") };     // step 4a: the third age's streets (the notes of step 4a-third-age section 9)
	constexpr int32 NPeople = 11, CartGoods = 11, CartHay = 12, Rider = 13, CowA = 14, CowB = 15, Sheep = 16, CarA = 17, CarB = 18, CarC = 19, Bus = 20, Van = 21, CarD = 22, People1955 = 23;     // (People1955 .. +10: the same eleven as 0 .. 10)

	// edges as the core: 0 W, 1 E, 2 S, 3 N
	FVector2D Edge(int32 E) { return E == 0 ? FVector2D(-1, 0) : E == 1 ? FVector2D(1, 0) : E == 2 ? FVector2D(0, -1) : FVector2D(0, 1); }
	FIntPoint Step(int32 E) { return E == 0 ? FIntPoint(-1, 0) : E == 1 ? FIntPoint(1, 0) : E == 2 ? FIntPoint(0, -1) : FIntPoint(0, 1); }
	uint32 Mix(uint32 A, uint32 B)
	{
		uint32 H = A * 0x9E3779B1u ^ (B + 0x7F4A7C15u) * 0x85EBCA77u;
		H ^= H >> 16; H *= 0x7FEB352Du; H ^= H >> 15; H *= 0x846CA68Bu; H ^= H >> 16;
		return H ? H : 1u;
	}
	float WrapDeg(float A) { A = FMath::Fmod(A + 180.0f, 360.0f); if (A < 0.0f) { A += 360.0f; } return A - 180.0f; }
	/** life-works: where along a platform someone stands (0..1). Its middle third lies under the canopy, where the
	 *  camera does not see them: two in three stand towards the open ends. */
	float PlatformSpot(float A, float B)
	{
		if (B >= 0.65f) { return FMath::Lerp(0.08f, 0.92f, A); }
		return A < 0.5f ? FMath::Lerp(0.05f, 0.30f, A * 2.0f) : FMath::Lerp(0.70f, 0.95f, (A - 0.5f) * 2.0f);
	}
}

AWbPeople::AWbPeople()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AWbPeople* AWbPeople::Get(UWorld* World)
{
	if (!World) { return nullptr; }
	if (GPeople.IsValid() && GPeople->GetWorld() == World) { return GPeople.Get(); }
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWbPeople* L = World->SpawnActor<AWbPeople>(FVector::ZeroVector, FRotator::ZeroRotator, P);
	GPeople = L;
	return L;
}

float AWbPeople::Rand(uint32& S)
{
	S ^= S << 13; S ^= S >> 17; S ^= S << 5;
	return float(S & 0xFFFFFF) / float(0x1000000);
}

FIntVector4 AWbPeople::Counts() const
{
	FIntVector4 C(0, 0, 0, 0);
	for (const FMover& Mv : Movers)
	{
		switch (Mv.Kind)
		{
		case EKind::Walker: case EKind::Square: case EKind::Field: ++C.X; break;
		case EKind::Platform: ++C.Y; break;
		case EKind::Cart: ++C.Z; break;
		case EKind::Animal: ++C.W; break;
		}
	}
	return C;
}

// ------------------------------------------------------------------------------------------------------ the map

bool AWbPeople::RoadAt(int32 X, int32 Y) const
{
	return X >= 0 && Y >= 0 && X < MapW && Y < MapH && (Road[Y * MapW + X] & 64);
}

uint8 AWbPeople::LinksAt(int32 X, int32 Y) const
{
	return RoadAt(X, Y) ? (Road[Y * MapW + X] & 15) : 0;
}

void AWbPeople::Scan()
{
	const wbg::Core& Core = Game->Core();
	const wbg::Changes Ch = Core.changed_since(Revision);
	const bool bFull = !bScanned || Ch.all || Ch.revision < Revision || Core.width() != MapW || Core.height() != MapH;
	if (!bFull && Ch.tiles.empty() && !Ch.structures) { Revision = Ch.revision; return; }
	auto ReadRoad = [&](int32 X, int32 Y)
	{
		const wbg::Tile Tl = Core.tile(X, Y);
		uint8 V = 0;
		if (Tl.road)
		{
			const wbg::RoadTile Rd = Core.road(X, Y);
			V = uint8(Rd.links & 15) | (Rd.town_street ? 16 : 0) | (Rd.crossing ? 32 : 0) | 64;
		}
		Road[Y * MapW + X] = V;
	};
	if (bFull)
	{
		MapW = Core.width(); MapH = Core.height();
		bScanned = true;
		Road.Init(0, MapW * MapH);
		bPassengerGame = false;
		Doors.Reset();
		Squares.Reset();
		Pastures.Reset();
		TMap<uint32, int32> Blocks;
		for (int32 Y = 0; Y < MapH; ++Y)
		{
			for (int32 X = 0; X < MapW; ++X)
			{
				ReadRoad(X, Y);
				const wbg::Tile Tl = Core.tile(X, Y);
				if (Tl.house)
				{
					const wbg::House Hs = Core.house(X, Y);
					if (Hs.kind == wbg::HouseKind::Square) { Squares.Add(FIntPoint(X, Y)); continue; }
					// the door: on the front wall (2.5 m in from the tile's edge towards the road), near the middle
					const double A = FMath::DegreesToRadians(double(Hs.yaw_deg));
					const FVector2D F(FMath::Cos(A), FMath::Sin(A));
					const FIntPoint RoadTile(X + FMath::RoundToInt(F.X), Y + FMath::RoundToInt(F.Y));
					uint32 H = Mix(uint32(X) * 7919u + uint32(Y), 0xD002u);
					const float Side = (Rand(H) - 0.5f) * 4.0f * M;
					FDoor D;
					D.Out = F;
					D.Pos = FVector2D(X + 0.5, Y + 0.5) + F * (0.5f - 2.7f * M) + FVector2D(-F.Y, F.X) * Side;
					Doors.FindOrAdd(RoadTile).Add(D);
				}
				else if (Tl.field)
				{
					const wbg::Field Fd = Core.field(X, Y);
					// pastures (5) for the herds; corn, ploughland and hay (0, 1, 3, 4) for a farm hand at work
					if (Fd.field && Fd.crop != 2)
					{
						int32& Ix = Blocks.FindOrAdd(Fd.block, -1);
						if (Ix < 0) { Ix = Pastures.Num(); Pastures.AddDefaulted(); Pastures[Ix].bCrop = Fd.crop != 5; }
						Pastures[Ix].Tiles.Add(FIntPoint(X, Y));
					}
				}
			}
		}
	}
	else
	{
		for (const wbg::TileRef& Tr : Ch.tiles) { if (Tr.x >= 0 && Tr.y >= 0 && Tr.x < MapW && Tr.y < MapH) { ReadRoad(Tr.x, Tr.y); } }
	}
	// the platforms' walking lanes: 3 m off the track on both sides of every row, its whole length
	const int32 OldLanes = Lanes.Num();
	Lanes.Reset();
	for (const wbg::StationView& Sv : Core.station_views())
	{
		TMap<int32, TArray<const wbg::PlatformView*>> Rows;
		for (const wbg::PlatformView& Pv : Sv.tiles) { Rows.FindOrAdd(Pv.row).Add(&Pv); }
		for (auto& It : Rows)
		{
			const TArray<const wbg::PlatformView*>& T = It.Value;
			const wbg::PlatformView* Lo = T[0], *Hi = T[0];
			for (const wbg::PlatformView* Pv : T) { if (Pv->pos < Lo->pos) { Lo = Pv; } if (Pv->pos > Hi->pos) { Hi = Pv; } }
			const FVector2D Ax = Lo->axis == 0 ? FVector2D(1, 0) : FVector2D(0, 1);
			const FVector2D N(-Ax.Y, Ax.X);
			FVector2D C0(Lo->x + 0.5, Lo->y + 0.5), C1(Hi->x + 0.5, Hi->y + 0.5);
			if (FVector2D::DotProduct(C1 - C0, Ax) < 0.0) { Swap(C0, C1); }
			for (int32 s = -1; s <= 1; s += 2)
			{
				FLane L;
				L.A = C0 - Ax * 0.42 + N * (s * 3.0f * M);
				L.B = C1 + Ax * 0.42 + N * (s * 3.0f * M);
				L.Z = float(Lo->z * Wb::LevelUU + 95.0);
				L.Station = Sv.id;
				L.Row = It.Key;
				L.Side = N * double(s);
				Lanes.Add(L);
			}
		}
	}
	if (bFull) { Populate(false); }
	else if (Lanes.Num() != OldLanes)
	{
		// the stations changed: their people again
		Movers.RemoveAll([](const FMover& Mv) { return Mv.Kind == EKind::Platform; });
		Populate(true);
	}
	Revision = Ch.revision;
}

void AWbPeople::Populate(bool bPlatformsOnly)
{
	const FWbTune& T = FWbTune::Get();
	const wbg::Core& Core = Game->Core();
	TArray<FMover> Out;
	auto Avail = [&](int32 Mesh) { return Mesh < MeshNames.Num() && InstCount.IsValidIndex(Mesh) && Ism[Mesh] != nullptr; };
	// step 4a: from the third age the people wear the 1950s (their models when the art has them, each its own era twin)
	const int32 PeopleAt = bCarsAge && Avail(People1955) ? People1955 : 0;
	auto PickPerson = [&](uint32& R) { for (int32 k = 0; k < 8; ++k) { const int32 m = PeopleAt + FMath::Min(NPeople - 1, int32(Rand(R) * NPeople)); if (Avail(m)) { return m; } } return -1; };
	const float PScale = T.F(TEXT("life.people_scale"), 1.3f);
	auto PersonScale = [&](int32 Mesh, uint32& R) { return PScale * (((Mesh >= 9 && Mesh < NPeople) || Mesh >= People1955 + 9) ? 0.68f : 1.0f) * FMath::Lerp(0.94f, 1.05f, Rand(R)); };
	// towns: walkers on their streets, carts on their roads
	if (!bPlatformsOnly)
	{
		TMap<uint32, TArray<FIntPoint>> Streets, Roads;
		for (int32 Y = 0; Y < MapH; ++Y)
		{
			for (int32 X = 0; X < MapW; ++X)
			{
				const uint8 V = Road[Y * MapW + X];
				if (!(V & 64) || (V & 32) || !(V & 15)) { continue; }
				const uint32 Town = Core.tile(X, Y).town;
				Roads.FindOrAdd(Town).Add(FIntPoint(X, Y));
				if (V & 16) { Streets.FindOrAdd(Town).Add(FIntPoint(X, Y)); }
			}
		}
		auto PlaceOnRoad = [&](FMover& Mv, const TArray<FIntPoint>& Tiles)
		{
			Mv.Tile = Tiles[FMath::Min(Tiles.Num() - 1, int32(Rand(Mv.Rng) * Tiles.Num()))];
			const uint8 L = LinksAt(Mv.Tile.X, Mv.Tile.Y);
			TArray<int32> Ed;
			for (int32 e = 0; e < 4; ++e) { if (L & (1 << e)) { Ed.Add(e); } }
			Mv.In = uint8(Ed[FMath::Min(Ed.Num() - 1, int32(Rand(Mv.Rng) * Ed.Num()))]);
			TArray<int32> Ex;
			for (int32 e : Ed) { if (e != Mv.In) { Ex.Add(e); } }
			Mv.Out = Ex.Num() ? uint8(Ex[FMath::Min(Ex.Num() - 1, int32(Rand(Mv.Rng) * Ex.Num()))]) : Mv.In;
			FVector2D D; float Len;
			RoadPoint(Mv, 0.0f, D, Len);
			Mv.S = Rand(Mv.Rng) * Len;
			Mv.Mode = EMode::Road;
		};
		const float PerHouse = T.F(TEXT("life.people_per_house"), 2.5f);
		const int32 MaxPer = int32(T.F(TEXT("life.people_max_town"), 150.0f));
		for (const wbg::Town& Tw : Core.towns())
		{
			const TArray<FIntPoint>* St = Streets.Find(Tw.id);
			if (T.F(TEXT("life.people"), 1.0f) > 0.5f && St && St->Num() > 0)
			{
				const int32 N = FMath::Clamp(int32(Tw.houses * PerHouse), 3, MaxPer);
				for (int32 i = 0; i < N; ++i)
				{
					FMover Mv;
					Mv.Kind = EKind::Walker;
					Mv.Rng = Mix(Tw.id * 131u + uint32(i), 0x9E0Bu);
					Mv.Mesh = PickPerson(Mv.Rng);
					if (Mv.Mesh < 0) { break; }
					Mv.Scale = PersonScale(Mv.Mesh, Mv.Rng);
					Mv.Speed = FMath::Lerp(110.0f, 145.0f, Rand(Mv.Rng));
					Mv.Stride = 150.0f * Mv.Scale / PScale;
					Mv.Lane = FMath::Lerp(2.35f, 2.75f, Rand(Mv.Rng));
					PlaceOnRoad(Mv, *St);
					// some start inside a house and come out later
					if (Rand(Mv.Rng) < 0.15f) { Mv.Mode = EMode::Inside; Mv.T = Rand(Mv.Rng) * 20.0f; Mv.Fade = 0.0f; Mv.FadeTo = 0.0f; Mv.Door = FIntPoint(-1, -1); }
					Out.Add(Mv);
				}
			}
			const TArray<FIntPoint>* Rd = Roads.Find(Tw.id);
			if (T.F(TEXT("life.carts"), 1.0f) > 0.5f && Rd && Rd->Num() > 0)
			{
				// step 4a: from the third age the towns' streets have rounded cars of the 1950s, a van, and in a town of 32
				// houses or more one bus, instead of the horse carts (the carts keep the farm tracks); only once the art's
				// cars are imported (the carts stay until then)
				const bool bCars = bCarsAge && Avail(CarA);
				const int32 N = FMath::Clamp(1 + Tw.houses / int32(FMath::Max(1.0f, T.F(TEXT("life.carts_houses"), 22.0f))) + (bCars ? 1 : 0), 1, bCars ? 5 : 4);
				for (int32 i = 0; i < N; ++i)
				{
					FMover Mv;
					Mv.Kind = EKind::Cart;
					Mv.Rng = Mix(Tw.id * 977u + uint32(i), 0xCA27u);
					const float Pick = Rand(Mv.Rng);
					Mv.Mesh = Pick < 0.45f ? CartGoods : Pick < 0.75f ? CartHay : Rider;
					if (bCars)
					{
						Mv.Mesh = i == 0 && Tw.houses >= int32(T.F(TEXT("life.bus_houses"), 32.0f)) && Avail(Bus) ? Bus : Pick < 0.25f ? CarA : Pick < 0.5f ? CarB : Pick < 0.7f ? CarC : Pick < 0.86f ? CarD : Van;
						if (!Avail(Mv.Mesh)) { Mv.Mesh = CarA; }
					}
					if (!Avail(Mv.Mesh)) { continue; }
					Mv.Scale = bCars ? T.F(TEXT("life.cars_scale"), 1.1f) : T.F(TEXT("life.carts_scale"), 1.15f);
					Mv.Speed = bCars ? (Mv.Mesh == Bus ? 260.0f : FMath::Lerp(300.0f, 380.0f, Rand(Mv.Rng))) : Mv.Mesh == Rider ? 175.0f : FMath::Lerp(140.0f, 160.0f, Rand(Mv.Rng));
					Mv.Stride = 190.0f;
					Mv.Lane = T.F(TEXT("life.carts_lane_m"), 1.45f);
					PlaceOnRoad(Mv, *Rd);
					Out.Add(Mv);
				}
			}
		}
		// market squares: a few people milling about
		if (T.F(TEXT("life.people"), 1.0f) > 0.5f)
		{
			for (int32 i = 0; i < Squares.Num(); ++i)
			{
				const int32 N = int32(T.F(TEXT("life.people_square"), 4.0f));
				for (int32 k = 0; k < N; ++k)
				{
					FMover Mv;
					Mv.Kind = EKind::Square;
					Mv.Rng = Mix(uint32(Squares[i].X) * 7u + uint32(Squares[i].Y) * 131u + uint32(k), 0x5A0Au);
					Mv.Mesh = PickPerson(Mv.Rng);
					if (Mv.Mesh < 0) { break; }
					Mv.Scale = PersonScale(Mv.Mesh, Mv.Rng);
					Mv.Speed = FMath::Lerp(90.0f, 125.0f, Rand(Mv.Rng));
					Mv.Stride = 150.0f * Mv.Scale / PScale;
					Mv.Home = i;
					const float A = Rand(Mv.Rng) * 2.0f * PI, R = FMath::Lerp(2.6f, 6.0f, Rand(Mv.Rng)) * M;
					Mv.P = FVector2D(Squares[i].X + 0.5, Squares[i].Y + 0.5) + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R;
					Mv.Mode = EMode::Idle; Mv.T = Rand(Mv.Rng) * 6.0f;
					Mv.Yaw = Rand(Mv.Rng) * 360.0f; Mv.bYawSet = true;
					Out.Add(Mv);
				}
			}
		}
		// pastures: a small herd on some of them
		if (T.F(TEXT("life.farm"), 1.0f) > 0.5f)
		{
			const float Share = T.F(TEXT("life.farm_share"), 0.7f);
			for (int32 i = 0; i < Pastures.Num(); ++i)
			{
				const FPasture& Pa = Pastures[i];
				uint32 H = Mix(uint32(Pa.Tiles[0].X) * 7919u + uint32(Pa.Tiles[0].Y), 0xC0A5u);
				if (Pa.bCrop)
				{
					// now and then a farm hand walking the field
					if (Rand(H) >= T.F(TEXT("life.farm_workers"), 0.35f)) { continue; }
					FMover Mv;
					Mv.Kind = EKind::Field;
					Mv.Rng = Mix(H, 77u);
					const int32 Hands[3] = { 1, 3, 7 };      // the flat cap, the shirt sleeves, the countrywoman
					Mv.Mesh = Hands[int32(Rand(Mv.Rng) * 2.99f)];
					if (!Avail(Mv.Mesh)) { continue; }
					Mv.Scale = PersonScale(Mv.Mesh, Mv.Rng);
					Mv.Speed = FMath::Lerp(75.0f, 95.0f, Rand(Mv.Rng));
					Mv.Stride = 140.0f * Mv.Scale / PScale;
					Mv.Home = i;
					const FIntPoint Tl = Pa.Tiles[FMath::Min(Pa.Tiles.Num() - 1, int32(Rand(Mv.Rng) * Pa.Tiles.Num()))];
					Mv.P = FVector2D(Tl.X + FMath::Lerp(0.2f, 0.8f, Rand(Mv.Rng)), Tl.Y + FMath::Lerp(0.2f, 0.8f, Rand(Mv.Rng)));
					Mv.Mode = EMode::Idle; Mv.T = Rand(Mv.Rng) * 6.0f;
					Mv.Yaw = Rand(Mv.Rng) * 360.0f; Mv.bYawSet = true;
					Out.Add(Mv);
					continue;
				}
				if (Rand(H) >= Share) { continue; }
				const bool bCows = Rand(H) < 0.55f;
				const int32 N = bCows ? FMath::Min(6, 2 + Pa.Tiles.Num() / 3) : FMath::Min(10, 4 + Pa.Tiles.Num() / 2);
				for (int32 k = 0; k < N; ++k)
				{
					FMover Mv;
					Mv.Kind = EKind::Animal;
					Mv.Rng = Mix(H, uint32(k) + 5u);
					Mv.Mesh = bCows ? (Rand(Mv.Rng) < 0.6f ? CowA : CowB) : Sheep;
					if (!Avail(Mv.Mesh)) { continue; }
					Mv.Scale = T.F(TEXT("life.farm_scale"), 1.25f) * FMath::Lerp(0.92f, 1.06f, Rand(Mv.Rng));
					Mv.Speed = bCows ? 55.0f : 50.0f;
					Mv.Stride = bCows ? 150.0f : 85.0f;
					Mv.Home = i;
					const FIntPoint Tl = Pa.Tiles[FMath::Min(Pa.Tiles.Num() - 1, int32(Rand(Mv.Rng) * Pa.Tiles.Num()))];
					Mv.P = FVector2D(Tl.X + FMath::Lerp(0.15f, 0.85f, Rand(Mv.Rng)), Tl.Y + FMath::Lerp(0.15f, 0.85f, Rand(Mv.Rng)));
					Mv.Mode = EMode::Idle; Mv.T = Rand(Mv.Rng) * 15.0f; Mv.Extra = Rand(Mv.Rng) < 0.7f ? 1.0f : 0.0f;
					Mv.Yaw = Rand(Mv.Rng) * 360.0f; Mv.bYawSet = true;
					Out.Add(Mv);
				}
			}
		}
	}
	// platforms: a few on every lane, and some kept back for when a train stands there
	if (T.F(TEXT("life.people"), 1.0f) > 0.5f)
	{
		for (int32 i = 0; i < Lanes.Num(); ++i)
		{
			FLane& L = Lanes[i];
			const float Len = float(FVector2D::Distance(L.A, L.B));
			const int32 Base = int32(T.F(TEXT("life.people_platform"), 0.9f) * Len + 0.5f);
			const int32 NB = int32(T.F(TEXT("life.people_boarders"), 1.5f) * Len + 1.0f);
			// life-works: those who wait are Base as before, and up to half the boarders more where the real counts say
			// the platform is full; the rest come and go with a train
			const int32 N = Base + (T.F(TEXT("life.works_platform"), 1.0f) > 0.5f ? NB / 2 : 0);
			L.Base = Base; L.Pool = N;
			LaneCounts(L);
			for (int32 k = 0; k < Base + NB; ++k)
			{
				FMover Mv;
				Mv.Kind = EKind::Platform;
				Mv.Rng = Mix(L.Station * 31u + uint32(i) * 7u + uint32(k), 0x91A7u);
				Mv.Mesh = PickPerson(Mv.Rng);
				if (Mv.Mesh < 0) { break; }
				Mv.Scale = PersonScale(Mv.Mesh, Mv.Rng);
				Mv.Speed = FMath::Lerp(105.0f, 140.0f, Rand(Mv.Rng));
				Mv.Stride = 150.0f * Mv.Scale / PScale;
				Mv.Home = i;
				{ const float Ua = Rand(Mv.Rng), Ub = Rand(Mv.Rng); Mv.P = FMath::Lerp(L.A, L.B, double(PlatformSpot(Ua, Ub))); }
				Mv.Yaw = FMath::RadiansToDegrees(FMath::Atan2(-L.Side.Y, -L.Side.X)); Mv.bYawSet = true;
				Mv.bBoarder = k >= N;
				Mv.Slot = k;
				if (Mv.bBoarder || k >= L.Want) { Mv.Mode = EMode::Hidden; Mv.Fade = Mv.FadeTo = 0.0f; }
				else { Mv.Mode = EMode::Idle; Mv.T = Rand(Mv.Rng) * 12.0f; }
				Out.Add(Mv);
			}
		}
	}
	if (bPlatformsOnly) { Movers.Append(Out); }
	else { Movers = MoveTemp(Out); }
	const FIntVector4 C = Counts();
	UE_LOG(LogWb, Display, TEXT("LogWb: people: %d in the streets and squares, %d on platforms (%d lanes), %d carts, %d animals (%d pastures)"), C.X, C.Y, Lanes.Num(), C.Z, C.W, Pastures.Num());
	int32 Shown = 0;
	for (const FMover& Mv : Movers)
	{
		if (Mv.Kind == EKind::Animal && Shown < 6) { ++Shown; UE_LOG(LogWb, Display, TEXT("LogWb: people: %s at tile %.1f %.1f"), *MeshNames[Mv.Mesh].ToString(), Mv.P.X, Mv.P.Y); }
	}
	for (int32 i = 0; i < FMath::Min(4, Squares.Num()); ++i) { UE_LOG(LogWb, Display, TEXT("LogWb: people: a market square at tile %d %d"), Squares[i].X, Squares[i].Y); }
}

// ------------------------------------------------------------------------------------------------------ roads

FVector2D AWbPeople::RoadPoint(const FMover& Mv, float S, FVector2D& Dir, float& Len) const
{
	const FVector2D C(Mv.Tile.X + 0.5, Mv.Tile.Y + 0.5);
	const FVector2D Din = Edge(Mv.In), Dout = Edge(Mv.Out);
	const FVector2D Tv = -Din;
	const FVector2D R(Tv.Y, -Tv.X);         // right of the way (map: x east, y north)
	const float D = Mv.Lane * M;
	if (Mv.Out == (Mv.In ^ 1))
	{
		Len = 1.0f;
		Dir = Tv;
		return C + Din * 0.5 + R * D + Tv * S;
	}
	if (Mv.Out == Mv.In)
	{
		// a dead end: in to the middle, round in a half circle, back out on the other side
		Len = 1.0f + PI * D;
		if (S < 0.5f) { Dir = Tv; return C + Din * 0.5 + R * D + Tv * S; }
		if (S < 0.5f + PI * D)
		{
			const float Th = (S - 0.5f) / D;
			Dir = -R * FMath::Sin(Th) + Tv * FMath::Cos(Th);
			return C + R * (D * FMath::Cos(Th)) + Tv * (D * FMath::Sin(Th));
		}
		const float U = S - 0.5f - PI * D;
		Dir = -Tv;
		return C - R * D - Tv * U;
	}
	// a bend: a quarter circle round the tile's corner between the two edges
	const FVector2D K = C + (Din + Dout) * 0.5;
	const bool bRight = FVector2D::DotProduct(R, Dout) > 0.0;
	const float Rad = bRight ? 0.5f - D : 0.5f + D;
	const FVector2D E0 = C + Din * 0.5 + R * D - K;
	const float A0 = FMath::Atan2(E0.Y, E0.X);
	const float Sg = bRight ? -1.0f : 1.0f;
	Len = Rad * HALF_PI;
	const float A = A0 + Sg * S / Rad;
	Dir = FVector2D(-FMath::Sin(A), FMath::Cos(A)) * Sg;
	return K + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rad;
}

float AWbPeople::RoadZ(const FVector2D& P) const
{
	const AWbLand* Land = Game->GetLand();
	float Z = float(Land->SurfaceLevel(P.X, P.Y) * Wb::LevelUU) + 4.0f;
	const int32 X = FMath::FloorToInt(P.X), Y = FMath::FloorToInt(P.Y);
	if (RoadAt(X, Y) && (Road[Y * MapW + X] & 32))
	{
		// over a level crossing: up the ramps to the planking at the rail head (art/blender/tiles/town.py rd_crossing)
		const wbg::RoadTile Rd = Game->Core().road(X, Y);
		const double U = (Rd.rail_axis == 0 ? FMath::Abs(P.Y - (Y + 0.5)) : FMath::Abs(P.X - (X + 0.5))) * 16.0;
		Z = float(Rd.z_mid * Wb::LevelUU) + 53.0f * FMath::Clamp(float((3.9 - U) / 2.25), 0.0f, 1.0f) + 4.0f;
	}
	return Z;
}

void AWbPeople::NextTile(FMover& Mv)
{
	const FIntPoint N = Mv.Tile + Step(Mv.Out);
	const uint8 Back = uint8(Mv.Out ^ 1);
	const uint8 L = LinksAt(N.X, N.Y);
	if (!(L & (1 << Back)))
	{
		// the way is gone (a road ends without its dead-end mark): turn round here
		Swap(Mv.In, Mv.Out);
		Mv.S = 0.0f;
		return;
	}
	Mv.Tile = N;
	Mv.In = Back;
	Mv.S = 0.0f;
	TArray<int32> Ex;
	TArray<float> W;
	for (int32 e = 0; e < 4; ++e)
	{
		if (!(L & (1 << e)) || e == Back) { continue; }
		float Wt = (e == (Back ^ 1)) ? 2.2f : 1.0f;
		// walkers keep to the town: a lane out into the country is mostly passed by
		if (Mv.Kind == EKind::Walker)
		{
			const FIntPoint Nn = N + Step(e);
			if (RoadAt(Nn.X, Nn.Y) && !(Road[Nn.Y * MapW + Nn.X] & 16)) { Wt *= 0.15f; }
		}
		Ex.Add(e); W.Add(Wt);
	}
	if (Ex.Num() == 0) { Mv.Out = Mv.In; return; }
	float Sum = 0.0f;
	for (float w : W) { Sum += w; }
	float Pick = Rand(Mv.Rng) * Sum;
	Mv.Out = uint8(Ex.Last());
	for (int32 i = 0; i < Ex.Num(); ++i) { if (Pick < W[i]) { Mv.Out = uint8(Ex[i]); break; } Pick -= W[i]; }
	// a walker in a town street now and then calls at a door on its side of the way
	Mv.T = -1.0f;
	if (Mv.Kind == EKind::Walker && Mv.Out == (Mv.In ^ 1))
	{
		if (const TArray<FDoor>* Ds = Doors.Find(N))
		{
			const FVector2D Tv = -Edge(Mv.In), R(Tv.Y, -Tv.X), C(N.X + 0.5, N.Y + 0.5);
			for (const FDoor& D : *Ds)
			{
				if (FVector2D::DotProduct(D.Pos - C, R) <= 0.0) { continue; }
				if (Rand(Mv.Rng) < FWbTune::Get().F(TEXT("life.people_door_share"), 0.3f))
				{
					Mv.T = float(FVector2D::DotProduct(D.Pos - (C - Tv * 0.5), Tv));
					Mv.B = D.Pos;
					break;
				}
			}
		}
	}
}

void AWbPeople::StepStraight(FMover& Mv, float Dt, float Speed)
{
	const FVector2D D = Mv.B - Mv.P;
	const float Dist = float(D.Size());
	const float Stepped = FMath::Min(Dist, Speed / 1600.0f * Dt);
	if (Dist > 1e-5f)
	{
		Mv.P += D / Dist * Stepped;
		Mv.Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
	}
	Mv.Phase += Stepped * 1600.0f / Mv.Stride;
}

void AWbPeople::StepRoad(FMover& Mv, float Dt)
{
	const FWbTune& T = FWbTune::Get();
	AWbTownLife* TL = AWbTownLife::Get(GetWorld());
	FVector2D Dir; float Len;
	RoadPoint(Mv, Mv.S, Dir, Len);
	// closed gates ahead: wait short of the crossing (a cart with its horse's head at the tile's edge)
	const FIntPoint N = Mv.Tile + Step(Mv.Out);
	const bool bGateAhead = RoadAt(N.X, N.Y) && (Road[N.Y * MapW + N.X] & 32) && Mv.Out != Mv.In;
	const float Hold = Len - (Mv.Kind == EKind::Cart ? 3.2f : 0.6f) * M;
	if (bGateAhead && Mv.S >= Hold - 0.01f && TL && !TL->GatesOpen(N))
	{
		Mv.Mode = EMode::Wait;
		Mv.S = FMath::Max(Mv.S, FMath::Min(Mv.S, Hold));
		return;
	}
	Mv.Mode = EMode::Road;
	float Ds = Mv.Speed / 1600.0f * Dt;
	if (bGateAhead && TL && !TL->GatesOpen(N)) { Ds = FMath::Min(Ds, FMath::Max(0.0f, Hold - Mv.S)); }
	// a door on the way: turn off towards it
	if (Mv.Kind == EKind::Walker && Mv.T >= 0.0f && Mv.S < Mv.T && Mv.S + Ds >= Mv.T)
	{
		Mv.S = Mv.T;
		Mv.T = -1.0f;
		FVector2D D2; float L2;
		Mv.A = RoadPoint(Mv, Mv.S, D2, L2);
		Mv.P = Mv.A;
		Mv.Door = Mv.Tile;
		Mv.Mode = EMode::ToDoor;
		return;
	}
	Mv.S += Ds;
	Mv.Phase += Ds * 1600.0f / Mv.Stride;
	if (Mv.Kind == EKind::Cart) { Mv.Extra += Ds * 1600.0f / 62.0f / T.F(TEXT("life.carts_scale"), 1.15f); }
	while (Mv.S >= Len)
	{
		const float Over = Mv.S - Len;
		NextTile(Mv);
		Mv.S = Over;
		RoadPoint(Mv, Mv.S, Dir, Len);
	}
}

// ------------------------------------------------------------------------------------------------------ platforms, squares, pastures

void AWbPeople::StepPlatform(FMover& Mv, float Dt)
{
	if (!Lanes.IsValidIndex(Mv.Home)) { Mv.Mode = EMode::Hidden; Mv.FadeTo = 0.0f; return; }
	const FLane& L = Lanes[Mv.Home];
	const FVector2D Edge2 = -L.Side * (1.15f * M);      // from the lane towards the platform's edge
	const FVector2D Face = -L.Side;
	switch (Mv.Mode)
	{
	case EMode::Hidden:
		Mv.FadeTo = 0.0f;
		// without counts the extra waiting places are boarders too, as they were
		if (!Mv.bBoarder && (L.bCounts || Mv.Slot < L.Base))
		{
			// one of those who wait, not there now: comes along from the platform's end when the count rises
			if (Mv.Slot < L.Want && Mv.Fade < 0.01f && Rand(Mv.Rng) < Dt * 0.35f)
			{
				Mv.P = Rand(Mv.Rng) < 0.5f ? L.A : L.B;
				{ const float Ua = Rand(Mv.Rng), Ub = Rand(Mv.Rng); Mv.B = FMath::Lerp(L.A, L.B, double(PlatformSpot(Ua, Ub))); }
				Mv.Extra = 0.0f;
				Mv.Mode = EMode::Walk;
				Mv.FadeTo = 1.0f;
			}
			return;
		}
		if (L.bTrain && (!L.bCounts || L.bBoard || L.bAlight) && Mv.Fade < 0.01f && Rand(Mv.Rng) < Dt * 0.5f)
		{
			// one gets on (comes along the platform to the train) or off (from the train along the platform); with the
			// real counts only what the train does
			const bool bOn = !L.bCounts || L.bBoard, bOff = !L.bCounts || L.bAlight;
			const FVector2D Q = FMath::Lerp(L.A, L.B, double(FMath::Lerp(0.1f, 0.9f, Rand(Mv.Rng))));
			if (bOn && (!bOff || Rand(Mv.Rng) < 0.5f)) { Mv.P = Q + (L.B - L.A).GetSafeNormal() * (Rand(Mv.Rng) < 0.5f ? -1.0 : 1.0) * (6.0f * M); Mv.B = Q + Edge2; Mv.Extra = 1.0f; }
			else { Mv.P = Q + Edge2; Mv.B = Rand(Mv.Rng) < 0.5f ? L.A : L.B; Mv.Extra = 2.0f; }
			Mv.Mode = EMode::Walk;
			Mv.FadeTo = 1.0f;
		}
		return;
	case EMode::Walk:
	{
		StepStraight(Mv, Dt, Mv.Speed);
		const float Left = float(FVector2D::Distance(Mv.P, Mv.B));
		if (Mv.bBoarder || Mv.Extra > 0.5f)
		{
			// getting on: fade at the train's side; getting off: fade at the platform's end
			if (Left < 0.9f * M) { Mv.FadeTo = 0.0f; }
			if (Left < 1e-4f) { Mv.Mode = EMode::Hidden; Mv.Extra = 0.0f; }
			return;
		}
		if (Left < 1e-4f) { Mv.Mode = EMode::Idle; Mv.T = FMath::Lerp(4.0f, 22.0f, Rand(Mv.Rng)); }
		return;
	}
	default:
		if (Mv.Slot >= L.Want && Rand(Mv.Rng) < Dt * 0.6f)
		{
			// fewer wait than stand here: this one goes, into the train when it takes passengers on, else off the
			// platform's end (fading over the last metre, as at a door)
			const bool bToTrain = L.bTrain && (L.bBoard || !L.bCounts);
			Mv.B = bToTrain ? Mv.P + Edge2 : (FVector2D::DistSquared(Mv.P, L.A) < FVector2D::DistSquared(Mv.P, L.B) ? L.A : L.B);
			Mv.Extra = 1.0f;
			Mv.Mode = EMode::Walk;
			return;
		}
		Mv.T -= Dt;
		Mv.Phase += Dt * 0.16f;
		Mv.Yaw += WrapDeg(FMath::RadiansToDegrees(FMath::Atan2(Face.Y, Face.X)) - Mv.Yaw) * FMath::Min(1.0f, Dt * 1.5f);
		if (Mv.T <= 0.0f)
		{
			Mv.Mode = EMode::Walk;
			const float Here = float(FVector2D::DotProduct(Mv.P - L.A, (L.B - L.A).GetSafeNormal()) / FMath::Max(1e-4, FVector2D::Distance(L.A, L.B)));
			const float To = FMath::Clamp(Here + (Rand(Mv.Rng) - 0.5f) * 0.6f, 0.05f, 0.95f);
			Mv.B = FMath::Lerp(L.A, L.B, double(To));
		}
		return;
	}
}

void AWbPeople::StepWander(FMover& Mv, float Dt)
{
	if (Mv.Mode == EMode::Walk)
	{
		StepStraight(Mv, Dt, Mv.Speed);
		if (Mv.Kind == EKind::Animal) { Mv.Extra = FMath::Max(0.0f, Mv.Extra - Dt * 0.8f); }
		if (FVector2D::Distance(Mv.P, Mv.B) < 1e-4f)
		{
			Mv.Mode = EMode::Idle;
			Mv.T = Mv.Kind == EKind::Animal ? FMath::Lerp(8.0f, 28.0f, Rand(Mv.Rng)) : FMath::Lerp(3.0f, 14.0f, Rand(Mv.Rng));
			Mv.Rng ^= 0x55u;
		}
		return;
	}
	Mv.T -= Dt;
	Mv.Phase += Dt * (Mv.Kind == EKind::Animal ? 0.12f : 0.16f);
	if (Mv.Kind == EKind::Animal)
	{
		// grazing: the head goes down and stays, now and then comes up to look round
		const bool bHeadUp = FMath::Fmod(Mv.T, 9.0f) < 1.6f && (Mv.Rng & 1);
		Mv.Extra = FMath::Clamp(Mv.Extra + (bHeadUp ? -Dt : Dt) * 0.7f, 0.0f, 1.0f);
	}
	if (Mv.T > 0.0f) { return; }
	Mv.Mode = EMode::Walk;
	if (Mv.Kind == EKind::Square && Squares.IsValidIndex(Mv.Home))
	{
		// round the square, clear of the fountain in its middle
		const float A = Rand(Mv.Rng) * 2.0f * PI, R = FMath::Lerp(2.8f, 6.2f, Rand(Mv.Rng)) * M;
		Mv.B = FVector2D(Squares[Mv.Home].X + 0.5, Squares[Mv.Home].Y + 0.5) + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R;
		const FVector2D C(Squares[Mv.Home].X + 0.5, Squares[Mv.Home].Y + 0.5);
		// go round the middle, not through it
		const FVector2D Mid = (Mv.P + Mv.B) * 0.5;
		if (FVector2D::Distance(Mid, C) < 2.6f * M) { Mv.B = C + (Mv.P - C).GetRotated(Rand(Mv.Rng) < 0.5f ? 70.0f : -70.0f); }
	}
	else if ((Mv.Kind == EKind::Animal || Mv.Kind == EKind::Field) && Pastures.IsValidIndex(Mv.Home))
	{
		// a few metres to fresh grass, inside the pasture
		const TArray<FIntPoint>& Tl = Pastures[Mv.Home].Tiles;
		for (int32 k = 0; k < 6; ++k)
		{
			FVector2D Q = Mv.P + FVector2D(Rand(Mv.Rng) - 0.5f, Rand(Mv.Rng) - 0.5f) * (12.0f * M);
			if (Mv.Kind == EKind::Field)
			{
				// a farm hand goes along the rows, a good few metres at a time
				const float Dd = FMath::Lerp(5.0f, 14.0f, Rand(Mv.Rng)) * M * (Rand(Mv.Rng) < 0.5f ? -1.0f : 1.0f);
				Q = Mv.P + (Rand(Mv.Rng) < 0.5f ? FVector2D(Dd, 0.0) : FVector2D(0.0, Dd));
			}
			const FIntPoint Qt(FMath::FloorToInt(Q.X), FMath::FloorToInt(Q.Y));
			const FVector2D In(Q.X - Qt.X, Q.Y - Qt.Y);
			if (Tl.Contains(Qt) && In.X > 0.1 && In.X < 0.9 && In.Y > 0.1 && In.Y < 0.9) { Mv.B = Q; return; }
		}
		Mv.B = Mv.P;
	}
	else { Mv.B = Mv.P; }
}

/** life-works: how many wait on a lane, from the real passenger counts where the game has them. */
void AWbPeople::LaneCounts(FLane& L) const
{
	L.bCounts = false; L.bBoard = false; L.bAlight = false;
	L.Want = L.Base;
	if (!Game || !bPassengerGame || FWbTune::Get().F(TEXT("life.works_platform"), 1.0f) < 0.5f) { return; }
	const FWbPlatformPeople* P = Game->Chain().PlatformPeople(L.Station);
	if (!P) { return; }
	L.bCounts = true;
	L.bBoard = P->bBoarding; L.bAlight = P->bAlighting;
	const float Share = P->Cap > 0 ? FMath::Clamp(float(P->Waiting) / float(P->Cap), 0.0f, 1.0f) : 0.0f;
	// a few waiting already show as a few people (a station's cap is large): the platform fills fast at first, then slowly
	L.Want = P->Waiting > 0 ? FMath::Clamp(FMath::RoundToInt(FMath::Pow(Share, 0.4f) * L.Pool), 1, L.Pool) : 0;
}

void AWbPeople::Trains()
{
	// a game counts passengers once a station with room for them stands (step 2a's maps never do: their platforms keep
	// yesterday's people, for show)
	if (!bPassengerGame && Game) { for (const FWbPlatformPeople& P : Game->Chain().Platforms()) { if (P.Cap > 0) { bPassengerGame = true; break; } } }
	for (FLane& L : Lanes) { L.bTrain = false; LaneCounts(L); }
	if (Lanes.Num() == 0) { return; }
	const wbg::Core& Core = Game->Core();
	for (const wbg::Train& Tr : Core.trains(0.0f))
	{
		if (Tr.vehicles.empty() || FMath::Abs(Tr.speed_tiles_per_s) > 0.02f) { continue; }
		for (const wbg::Vehicle& V : Tr.vehicles)
		{
			if (V.in_depot) { continue; }
			const int32 X = FMath::FloorToInt(V.x), Y = FMath::FloorToInt(V.y);
			const uint32 St = Core.station_at(X, Y);
			if (!St) { continue; }
			const int32 Row = Core.platform(X, Y).row;
			for (FLane& L : Lanes) { if (L.Station == St && L.Row == Row) { L.bTrain = true; } }
		}
	}
}

// ------------------------------------------------------------------------------------------------------ drawing

void AWbPeople::Draw()
{
	const FWbTune& T = FWbTune::Get();
	const float Tiles = Rig ? float(Rig->TilesAcross()) : 40.0f;
	// nothing pops: they fade out as the view widens, while still a few pixels tall
	const float ZPeople = 1.0f - FMath::SmoothStep(T.F(TEXT("life.people_full_tiles"), 60.0f), T.F(TEXT("life.people_off_tiles"), 95.0f), Tiles);
	const float ZBig = 1.0f - FMath::SmoothStep(T.F(TEXT("life.carts_full_tiles"), 75.0f), T.F(TEXT("life.carts_off_tiles"), 115.0f), Tiles);
	// TTD's trick (as the chimney smoke and the water birds): drawn a little bigger as the view widens, so the streets
	// still read as busy at the normal zoom
	const float Wide = FMath::SmoothStep(T.F(TEXT("life.people_near_tiles"), 14.0f), T.F(TEXT("life.people_far_tiles"), 45.0f), Tiles);
	const float SPeople = FMath::Lerp(1.0f, T.F(TEXT("life.people_far_size"), 1.7f), Wide);
	const float SBig = FMath::Lerp(1.0f, T.F(TEXT("life.carts_far_size"), 1.35f), Wide);
	TArray<TArray<FTransform>> X; X.SetNum(Ism.Num());
	TArray<TArray<float>> Cd; Cd.SetNum(Ism.Num());
	for (const FMover& Mv : Movers)
	{
		const float Z = (Mv.Kind == EKind::Cart || Mv.Kind == EKind::Animal) ? ZBig : ZPeople;
		const float F = FMath::Clamp(Mv.Fade * Z, 0.0f, 1.0f);
		const FVector P = Wb::ToUE(Mv.P.X, Mv.P.Y, 0.0) + FVector(0, 0, Mv.Z);
		const bool bShown = F > 0.003f;
		X[Mv.Mesh].Add(FTransform(FRotator(0.0f, float(Wb::YawFromMapDeg(Mv.Yaw)), 0.0f), bShown ? P : FVector(P.X, P.Y, P.Z - 20000.0f), FVector(bShown ? Mv.Scale * ((Mv.Kind == EKind::Cart || Mv.Kind == EKind::Animal) ? SBig : SPeople) : 0.01f)));
		Cd[Mv.Mesh].Append({ FMath::Frac(Mv.Phase), Mv.Amt, Mv.Kind == EKind::Cart ? FMath::Fmod(Mv.Extra, 2.0f * PI) : Mv.Extra, F });
	}
	for (int32 m = 0; m < Ism.Num(); ++m)
	{
		UInstancedStaticMeshComponent* C = Ism[m];
		if (!C) { continue; }
		const int32 N = X[m].Num();
		// fix-2a: with last frame's transforms (motion vectors: no smear on a walking person, a cart, a grazing cow)
		if (Motion.Num() != Ism.Num()) { Motion.SetNum(Ism.Num()); }
		Motion[m].Set(C, X[m]);
		for (int32 i = 0; i < N; ++i) { C->SetCustomData(i, TArrayView<const float>(&Cd[m][i * 4], 4), i == N - 1); }
	}
}

void AWbPeople::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	if (!Game) { Game = UWbGame::Get(this); }
	if (!Rig) { for (TActorIterator<AWbCameraRig> It(GetWorld()); It; ++It) { Rig = *It; break; } }
	if (!Game || !Game->GetLand()) { return; }
	const FWbTune& T = FWbTune::Get();
	const bool bOn = T.F(TEXT("life.people"), 1.0f) > 0.5f || T.F(TEXT("life.carts"), 1.0f) > 0.5f || T.F(TEXT("life.farm"), 1.0f) > 0.5f;
	if (!bMeshes)
	{
		if (!bOn) { return; }
		bMeshes = true;
		FWbAssets& Assets = Game->Assets();
		const bool bShadow = T.F(TEXT("life.people_shadows"), 1.0f) > 0.5f;
		int32 Have = 0;
		for (int32 m = 0; m < int32(UE_ARRAY_COUNT(GMeshes)); ++m)
		{
			MeshNames.Add(GMeshes[m]);
			InstCount.Add(0);
			UInstancedStaticMeshComponent* C = nullptr;
			if (Assets.HasArt(GMeshes[m]))
			{
				C = NewObject<UInstancedStaticMeshComponent>(this);
				C->SetupAttachment(RootComponent);
				C->SetStaticMesh(Assets.Mesh(GMeshes[m]));
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				C->SetCastShadow(bShadow);
				C->SetMobility(EComponentMobility::Movable);
				C->NumCustomDataFloats = 4;
				C->bAffectDistanceFieldLighting = false;
				C->RegisterComponent();
				if (m < NPeople || m >= People1955)
				{
					// the clothes of 1900 are dark: lifted a little so people read against the road at the normal zoom
					if (UMaterialInstanceDynamic* Mid = C->CreateDynamicMaterialInstance(0)) { Mid->SetScalarParameterValue(TEXT("VcPow"), T.F(TEXT("life.people_vcpow"), 0.8f)); }
				}
				++Have;
			}
			Ism.Add(C);
		}
		UE_LOG(LogWb, Display, TEXT("LogWb: people: %d of %d life models found"), Have, int32(UE_ARRAY_COUNT(GMeshes)));
	}
	if (!bOn)
	{
		if (Movers.Num()) { Movers.Reset(); bScanned = false; Draw(); }
		return;
	}
	Dt = FMath::Clamp(Dt, 0.0f, 0.1f);
	// a switch or a count changed (wb.Set in the console): everyone placed again
	// step 4a: the third age's cars come with the turn's wave (the streets are placed again then)
	{
		const FWbTurn& Tn = Game->Chain().Turn();
		bCarsAge = Game->Chain().IsAge() && !Game->Chain().IsSandbox() && Game->Chain().Age() >= 2 && !(Tn.bOn && !Tn.bSkipped && Tn.T < Tn.B.WaveAt + 1.0f);
	}
	const FString Sig = FString::Printf(TEXT("%g %g %g %g %g %g %g %d"), T.F(TEXT("life.people"), 1.0f), T.F(TEXT("life.carts"), 1.0f), T.F(TEXT("life.farm"), 1.0f),
		T.F(TEXT("life.people_per_house"), 2.5f), T.F(TEXT("life.people_max_town"), 150.0f), T.F(TEXT("life.farm_share"), 0.7f), T.F(TEXT("life.carts_houses"), 22.0f), bCarsAge ? 1 : 0);
	if (Sig != Settings) { Settings = Sig; bScanned = false; }
	Scan();
	TrainClock -= Dt;
	if (TrainClock <= 0.0f) { TrainClock = 0.5f; Trains(); }
	const float FadeRate = 1.0f / FMath::Max(0.05f, T.F(TEXT("life.people_fade_s"), 0.8f));
	for (FMover& Mv : Movers)
	{
		const FVector2D Before = Mv.P;
		const float YawBefore = Mv.Yaw;
		float WalkTo = 1.0f;
		switch (Mv.Kind)
		{
		case EKind::Walker:
		case EKind::Cart:
			switch (Mv.Mode)
			{
			case EMode::Road:
			case EMode::Wait:
			{
				StepRoad(Mv, Dt);
				if (Mv.Mode == EMode::ToDoor) { break; }
				FVector2D Dir; float Len;
				Mv.P = RoadPoint(Mv, Mv.S, Dir, Len);
				Mv.Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
				Mv.FadeTo = 1.0f;
				if (Mv.Mode == EMode::Wait) { WalkTo = 0.0f; Mv.Phase += Dt * 0.16f; }
				break;
			}
			case EMode::ToDoor:
				StepStraight(Mv, Dt, Mv.Speed * 0.9f);
				if (FVector2D::Distance(Mv.P, Mv.B) < 1.0f * M) { Mv.FadeTo = 0.0f; }
				if (FVector2D::Distance(Mv.P, Mv.B) < 1e-4f) { Mv.Mode = EMode::Inside; Mv.T = FMath::Lerp(5.0f, 30.0f, Rand(Mv.Rng)); }
				break;
			case EMode::Inside:
				Mv.T -= Dt;
				Mv.FadeTo = 0.0f;
				WalkTo = 0.0f;
				if (Mv.T <= 0.0f && Mv.Fade < 0.01f)
				{
					if (Mv.Door.X < 0)
					{
						// started inside: come out of a door on the street it stands on
						FVector2D Dir; float Len;
						const FVector2D Q = RoadPoint(Mv, Mv.S, Dir, Len);
						Mv.A = Q;
						const TArray<FDoor>* Ds = Doors.Find(Mv.Tile);
						Mv.B = Ds && Ds->Num() ? (*Ds)[0].Pos : Q;
						Mv.P = Mv.B;
						Mv.Door = Mv.Tile;
					}
					// out again, back to the pavement
					Swap(Mv.A, Mv.B);
					Mv.Mode = EMode::FromDoor;
					Mv.FadeTo = 1.0f;
				}
				break;
			case EMode::FromDoor:
				StepStraight(Mv, Dt, Mv.Speed * 0.9f);
				if (FVector2D::Distance(Mv.P, Mv.B) < 1e-4f) { Mv.Mode = EMode::Road; Mv.T = -1.0f; }
				break;
			default: Mv.Mode = EMode::Road; break;
			}
			break;
		case EKind::Platform:
			StepPlatform(Mv, Dt);
			if (Mv.Mode != EMode::Walk) { WalkTo = 0.0f; }
			break;
		case EKind::Square:
		case EKind::Animal:
		case EKind::Field:
			StepWander(Mv, Dt);
			if (Mv.Mode != EMode::Walk) { WalkTo = 0.0f; }
			break;
		}
		if (Mv.Kind == EKind::Platform && Lanes.IsValidIndex(Mv.Home)) { Mv.Z = Lanes[Mv.Home].Z; }
		else if (Mv.Kind == EKind::Walker || Mv.Kind == EKind::Cart) { Mv.Z = RoadZ(Mv.P); }
		else { Mv.Z = float(Game->GetLand()->SurfaceLevel(Mv.P.X, Mv.P.Y) * Wb::LevelUU) + 3.0f; }
		if (Mv.Kind != EKind::Platform && Mv.Kind != EKind::Walker && Mv.Kind != EKind::Cart && Mv.Mode != EMode::Walk) { WalkTo = 0.0f; }
		if (FVector2D::DistSquared(Before, Mv.P) < 1e-12 && Mv.Mode != EMode::Road) { WalkTo = FMath::Min(WalkTo, 0.0f); }
		// turns are eased (a door, a corner of the square), never snapped
		if (Mv.bYawSet) { Mv.Yaw = YawBefore + WrapDeg(Mv.Yaw - YawBefore) * FMath::Min(1.0f, Dt * (Mv.Kind == EKind::Cart ? 4.0f : 7.0f)); }
		Mv.bYawSet = true;
		Mv.Amt = FMath::FInterpConstantTo(Mv.Amt, WalkTo, Dt, 3.0f);
		Mv.Fade = FMath::FInterpConstantTo(Mv.Fade, Mv.FadeTo, Dt, FadeRate);
	}
	Draw();
}
