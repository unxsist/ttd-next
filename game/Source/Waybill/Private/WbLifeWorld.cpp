#include "WbLifeWorld.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbGround.h"
#include "WbLand.h"
#include "WbRailSim.h"
#include "WbTerrain.h"

#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"

namespace
{
	constexpr double PlatformTop = 1.40;      // the platform kit: top above the ground
	constexpr double PlatformNear = 1.55;     // face, from the track centre
	constexpr double PlatformFar = 4.00;      // back
	constexpr double RampLength = 7.6;        // platform_ramp_8m: from the platform's end to its foot
	constexpr float MaxStep = 0.30f;          // a step up or down somebody takes without a ramp

	bool IsRoadKind(uint8 Kind)
	{
		return Kind == uint8(EWbGround::RoadCobble) || Kind == uint8(EWbGround::LaneDirt) || Kind == uint8(EWbGround::Paving) || Kind == uint8(EWbGround::Gravel);
	}
	bool IsCrop(uint8 Kind)
	{
		return Kind == uint8(EWbGround::FieldCereal) || Kind == uint8(EWbGround::FieldRapeseed) || Kind == uint8(EWbGround::FieldRoots) || Kind == uint8(EWbGround::FieldPloughed);
	}
}

FVector2D FWbLifeWorld::ObjectToMap(const FVector2D& ObjectPos, double BearingDeg, const FVector2D& Local)
{
	// Unrotated, the front (-Y) faces south: the asset's x is east and its y north. Bearings turn clockwise.
	const double T = FMath::DegreesToRadians(BearingDeg - 180.0);
	const double C = FMath::Cos(T), S = FMath::Sin(T);
	return ObjectPos + FVector2D(Local.X * C + Local.Y * S, -Local.X * S + Local.Y * C);
}

double FWbLifeWorld::GroundZ(double X, double Y) const
{
	return Terrain ? Terrain->HeightAt(X, Y) : 0.0;
}

bool FWbLifeWorld::Shore(double X, double Y, float& OutDistance, float& OutWaterZ) const
{
	return Terrain && Terrain->GetLand().Shore(X, Y, OutDistance, OutWaterZ);
}

void FWbLifeWorld::AddDeck(const FDeck& D)
{
	const int32 Index = Decks.Add(D);
	const double R = FMath::Sqrt(D.Hx * D.Hx + D.Hy * D.Hy);
	for (int32 Ty = FMath::FloorToInt32((D.C.Y - R) / 8.0); Ty <= FMath::FloorToInt32((D.C.Y + R) / 8.0); ++Ty)
	{
		for (int32 Tx = FMath::FloorToInt32((D.C.X - R) / 8.0); Tx <= FMath::FloorToInt32((D.C.X + R) / 8.0); ++Tx)
		{
			TileDecks.Add(Ty * 4096 + Tx, Index);
		}
	}
}

double FWbLifeWorld::Lift(double X, double Y) const
{
	if (Decks.Num() == 0) { return 0.0; }
	double Best = 0.0;
	const int32 Key = FMath::FloorToInt32(Y / 8.0) * 4096 + FMath::FloorToInt32(X / 8.0);
	for (auto It = TileDecks.CreateConstKeyIterator(Key); It; ++It)
	{
		const FDeck& D = Decks[It.Value()];
		const FVector2D R(X - D.C.X, Y - D.C.Y);
		const double Lx = FVector2D::DotProduct(R, D.Ax), Ly = FVector2D::DotProduct(R, D.Ay);
		if (FMath::Abs(Lx) > D.Hx || FMath::Abs(Ly) > D.Hy) { continue; }
		const double S = Ly / D.Hy;
		double L = FMath::Lerp(D.Z0, D.Z1, S * 0.5 + 0.5) + D.Crown * (1.0 - S * S);
		if (D.bAbsolute) { L -= GroundZ(X, Y); }
		Best = FMath::Max(Best, L);
	}
	return Best;
}

double FWbLifeWorld::SurfaceZ(double X, double Y) const
{
	return GroundZ(X, Y) + Lift(X, Y);
}

uint32 FWbLifeWorld::ParcelKey(double X, double Y) const
{
	if (!Terrain || !Terrain->GetGround().IsValid()) { return 0; }
	const FWbGround::FParcel P = Terrain->GetGround().ParcelAt(X, Y);
	return (uint32(P.Kind) | (uint32(P.Tone) << 8) | (uint32(P.Date) << 16) | (uint32(P.Hash) << 24)) ^ (uint32(P.Tiles) * 2654435761u);
}

bool FWbLifeWorld::StockFree(double X, double Y) const
{
	return (Flags(X, Y) & (Blocked | Soft)) == 0;
}

void FWbLifeWorld::Build(const AWbTerrain& InTerrain, FWbRailSim* Rail, bool bKeepPlaces)
{
	BuildFrom(InTerrain, Rail ? Rail->Snapshot() : nullptr, bKeepPlaces);
}

void FWbLifeWorld::BuildFrom(const AWbTerrain& InTerrain, std::shared_ptr<const wb::Snapshot> Snap, bool bKeepPlaces)
{
	const double T0 = FPlatformTime::Seconds();
	Terrain = &InTerrain;
	const FWbLand& Land = InTerrain.GetLand();
	const FWbMapData& Map = Land.GetMap();
	const FWbGround& Ground = InTerrain.GetGround();
	FWbAssets& Assets = FWbAssets::Get();
	// big maps and memory: 1 m cells over the ground's window round the camera (rebuilt when it moves, AWbLife::Tick),
	// not the whole map (a 32 km map would be 19 GB). Outside it nobody plans a route.
	OX = 0; OY = 0; NX = Map.W * 8; NY = Map.H * 8;
	if (Ground.IsValid() && Ground.bWindowed)
	{
		const int32 X0 = FMath::Clamp(FMath::FloorToInt32(Ground.Min), 0, NX), Y0 = FMath::Clamp(FMath::FloorToInt32(Ground.MinYM), 0, NY);
		const int32 X1 = FMath::Clamp(FMath::FloorToInt32(Ground.Min + Ground.Size()), 0, NX), Y1 = FMath::Clamp(FMath::FloorToInt32(Ground.MinYM + Ground.Size()), 0, NY);
		OX = X0; OY = Y0; NX = FMath::Max(0, X1 - X0); NY = FMath::Max(0, Y1 - Y0);
	}
	Flag.Init(0, NX * NY);
	Cost.Init(22, NX * NY);
	CellLift.Init(0.0f, NX * NY);
	// big maps and memory: when the grid follows the ground's window, the people hold indices into the platforms, doors and
	// links: those stay as they were first made; only the grid and the decks are worked out again.
	TArray<FWbLifeLink> KeptLinks; TArray<FWbLifeDoor> KeptDoors; TArray<FWbLifePlatform> KeptPlatforms;
	if (bKeepPlaces) { KeptLinks = MoveTemp(Links); KeptDoors = MoveTemp(Doors); KeptPlatforms = MoveTemp(Platforms); }
	Decks.Reset(); TileDecks.Reset(); Links.Reset(); Doors.Reset(); Platforms.Reset(); CellLinks.Reset();

	const wb::Map* Core = (Snap && Snap->map) ? &Snap->map->map : nullptr;

	// ---- Platforms and their end ramps, from the station tiles.
	if (Core)
	{
		const auto Side = [Core](int32 X, int32 Y, uint8 F, bool& bNS) -> bool
		{
			if (!Core->has_tile(X, Y)) { return false; }
			const wb::Tile& Tile = Core->tile(X, Y);
			if (Tile.station == 0 || (Tile.flags & F) == 0) { return false; }
			bNS = (Tile.track & wb::piece_bit(wb::kPieceNS)) != 0;
			return true;
		};
		// The whole map the first time; when the grid follows the ground's window (bKeepPlaces) the lists are kept as they
		// were and only the decks round the window are wanted, so only its tiles are looked at.
		const int32 TY0 = bKeepPlaces ? FMath::Max(0, OY / 8 - 32) : 0, TY1 = bKeepPlaces ? FMath::Min(Core->height(), (OY + NY) / 8 + 32) : Core->height();
		const int32 TX0 = bKeepPlaces ? FMath::Max(0, OX / 8 - 32) : 0, TX1 = bKeepPlaces ? FMath::Min(Core->width(), (OX + NX) / 8 + 32) : Core->width();
		for (int32 Y = TY0; Y < TY1; ++Y)
		{
			for (int32 X = TX0; X < TX1; ++X)
			{
				for (const uint8 F : { wb::kTilePlatformA, wb::kTilePlatformB })
				{
					bool bNS = false, bOther = false;
					if (!Side(X, Y, F, bNS)) { continue; }
					const int32 Dx = bNS ? 0 : 1, Dy = bNS ? 1 : 0;
					if (Side(X - Dx, Y - Dy, F, bOther) && bOther == bNS) { continue; }     // not the start of its run
					int32 Tiles = 1;
					while (Side(X + Dx * Tiles, Y + Dy * Tiles, F, bOther) && bOther == bNS) { ++Tiles; }
					FWbLifePlatform P;
					P.Along = FVector2D(Dx, Dy);
					// A is the west side of a north-south track, the south side of an east-west one.
					P.Side = (bNS ? FVector2D(-1, 0) : FVector2D(0, -1)) * (F == wb::kTilePlatformB ? -1.0 : 1.0);
					P.Start = bNS ? FVector2D((X + 0.5) * 8.0, Y * 8.0) : FVector2D(X * 8.0, (Y + 0.5) * 8.0);
					P.Length = Tiles * 8.0;
					P.Station = Core->tile(X, Y).station;
					Platforms.Add(P);
					const double Mid = (PlatformNear + PlatformFar) * 0.5, Half = (PlatformFar - PlatformNear) * 0.5;
					FDeck D;
					D.Ax = P.Side; D.Ay = P.Along; D.Hx = Half; D.Hy = P.Length * 0.5;
					D.C = P.At(P.Length * 0.5, Mid);
					D.Z0 = D.Z1 = PlatformTop;
					AddDeck(D);
					if (Core->has_tile(X - Dx, Y - Dy))
					{
						FDeck R = D;
						R.Hy = RampLength * 0.5; R.C = P.At(-RampLength * 0.5, Mid); R.Z0 = 0.0; R.Z1 = PlatformTop;
						AddDeck(R);
					}
					if (Core->has_tile(X + Dx * Tiles, Y + Dy * Tiles))
					{
						FDeck R = D;
						R.Hy = RampLength * 0.5; R.C = P.At(P.Length + RampLength * 0.5, Mid); R.Z0 = PlatformTop; R.Z1 = 0.0;
						AddDeck(R);
					}
				}
			}
		}
	}
	// ---- Road bridges: the deck runs from bank to bank over a crown.
	// When the lists are kept, things far outside the window change nothing here: they are not looked at.
	const auto Far = [this, bKeepPlaces](const FWbMapObject& O) { return bKeepPlaces && (O.Pos.X < OX - 64.0 || O.Pos.Y < OY - 64.0 || O.Pos.X > OX + NX + 64.0 || O.Pos.Y > OY + NY + 64.0); };
	for (const FWbMapObject& O : Map.Objects)
	{
		if (Far(O)) { continue; }
		if (!O.Asset.ToString().StartsWith(TEXT("bridge_road"))) { continue; }
		const FWbAssetInfo* Info = Assets.Resolve(O.Asset);
		const FVector* Ra = Info ? Info->Anchors.Find(TEXT("road_a")) : nullptr;
		const FVector* Rb = Info ? Info->Anchors.Find(TEXT("road_b")) : nullptr;
		const FVector A3 = Ra ? *Ra : FVector(0, -4, 0), B3 = Rb ? *Rb : FVector(0, 4, 0);
		const FVector2D A = ObjectToMap(O.Pos, O.Bearing, FVector2D(A3.X, A3.Y)), B = ObjectToMap(O.Pos, O.Bearing, FVector2D(B3.X, B3.Y));
		FDeck D;
		D.Ay = (B - A).GetSafeNormal();
		D.Ax = FVector2D(D.Ay.Y, -D.Ay.X);
		D.C = (A + B) * 0.5;
		D.Hy = FVector2D::Distance(A, B) * 0.5 + 0.6;
		D.Hx = 1.7;
		const FVector2D EndA = A - D.Ay * 0.6, EndB = B + D.Ay * 0.6;
		D.Z0 = GroundZ(EndA.X, EndA.Y);
		D.Z1 = GroundZ(EndB.X, EndB.Y);
		const FVector* Crown = Info ? Info->Anchors.Find(TEXT("crown")) : nullptr;
		D.Crown = Crown ? Crown->Z : 0.85;
		D.bAbsolute = true;
		AddDeck(D);
	}

	// ---- The grid.
	const bool bGround = Ground.IsValid();
	// big maps and memory: rows in parallel (every cell reads the land and the ground and writes only itself), so the
	// grid's rebuild when the ground's window moves is a short pause, not a hitch.
	ParallelFor(NY, [&](int32 Cy)
	{
		for (int32 Cx = 0; Cx < NX; ++Cx)
		{
			const double X = Cx + OX + 0.5, Y = Cy + OY + 0.5;
			const int32 C = Cy * NX + Cx;
			const int32 Tx = (Cx + OX) / 8, Ty = (Cy + OY) / 8;
			const uint8 Kind = Map.Ground[Map.TileIndex(Tx, Ty)];
			const float L = float(Lift(X, Y));
			CellLift[C] = L;
			uint8 F = 0;
			const bool bDeck = L > 0.02f;
			if (bDeck) { F |= Deck; }
			float SD = 99.0f, WZ = 0.0f;
			const bool bShore = Land.Shore(X, Y, SD, WZ);
			if (bShore && SD < 0.0f) { F |= Water; }
			const float Barrier = bGround ? Ground.Sample(Ground.Barrier, X, Y, 99.0f) : 99.0f;
			const float Building = bGround ? Ground.Sample(Ground.Building, X, Y, 99.0f) : 99.0f;
			const float Track = bGround ? Ground.Sample(Ground.Track, X, Y, 99.0f) : 99.0f;
			const float RoadD = bGround ? Ground.Sample(Ground.Road, X, Y, 99.0f) : 99.0f;
			bool bCross = false;
			if (Track < 3.0f && Core && Core->has_tile(Tx, Ty))
			{
				// A lane over the line, or a yard with a siding through it: walked across.
				const wb::Tile& Tile = Core->tile(Tx, Ty);
				bCross = Tile.track != 0 && Tile.station == 0 && IsRoadKind(Kind);
			}
			if (Track < 1.6f) { F |= Rails; }
			if (bCross) { F |= Crossing; }
			if (RoadD < 2.0f) { F |= Road; }
			const bool bWet = bShore && SD < 0.4f && !bDeck;
			if (bWet || Barrier < 0.6f || Building < 0.45f || (Track < 1.6f && !bCross)) { F |= Blocked; }
			// Stock keeps further from everything, and never leaves the grass for a deck or the map's edge.
			if ((bShore && SD < 0.9f) || Barrier < 0.85f || Building < 1.2f || Track < 3.4f || bDeck || Cx < 2 || Cy < 2 || Cx >= NX - 2 || Cy >= NY - 2) { F |= Soft; }
			Flag[C] = F;
			int32 K = 22;
			if (RoadD < 2.2f) { K = 10; }
			else if (IsRoadKind(Kind)) { K = 13; }
			else if (bDeck) { K = 11; }
			else if (Kind == uint8(EWbGround::Grass)) { K = 22; }
			else if (Kind == uint8(EWbGround::Meadow) || Kind == uint8(EWbGround::Pasture)) { K = 30; }
			else if (Kind == uint8(EWbGround::Garden)) { K = 44; }
			else if (IsCrop(Kind)) { K = 80; }
			else if (Kind == uint8(EWbGround::ForestFloor)) { K = 34; }
			else { K = 34; }
			if (Barrier < 1.2f || Building < 1.0f) { K += 5; }       // nobody walks along a wall with a sleeve on it
			if (bCross && Track < 2.2f) { K += 4; }
			Cost[C] = uint8(K);
		}
	});

	// ---- Things that stand in the way, doors, and the ways through and over.
	const auto BlockBox = [this](const FVector2D& Pos, double Bearing, FVector2D Min, FVector2D Max, uint8 Bits)
	{
		const FVector2D Corners[4] = { ObjectToMap(Pos, Bearing, Min), ObjectToMap(Pos, Bearing, FVector2D(Max.X, Min.Y)), ObjectToMap(Pos, Bearing, Max), ObjectToMap(Pos, Bearing, FVector2D(Min.X, Max.Y)) };
		FBox2D Box(ForceInit);
		for (const FVector2D& P : Corners) { Box += P; }
		const double T = FMath::DegreesToRadians(Bearing - 180.0), Cs = FMath::Cos(T), Sn = FMath::Sin(T);
		for (int32 Cy = FMath::FloorToInt32(Box.Min.Y); Cy <= FMath::FloorToInt32(Box.Max.Y); ++Cy)
		{
			for (int32 Cx = FMath::FloorToInt32(Box.Min.X); Cx <= FMath::FloorToInt32(Box.Max.X); ++Cx)
			{
				const int32 Lx = Cx - OX, Ly = Cy - OY;
				if (Lx < 0 || Ly < 0 || Lx >= NX || Ly >= NY) { continue; }
				const FVector2D R(Cx + 0.5 - Pos.X, Cy + 0.5 - Pos.Y);
				const FVector2D Lp(R.X * Cs - R.Y * Sn, R.X * Sn + R.Y * Cs);      // back into the object's space
				if (Lp.X >= Min.X && Lp.X <= Max.X && Lp.Y >= Min.Y && Lp.Y <= Max.Y) { Flag[Ly * NX + Lx] |= Bits; }
			}
		}
	};
	const auto BlockDisc = [this](const FVector2D& Pos, double R, uint8 Bits)
	{
		for (int32 Cy = FMath::FloorToInt32(Pos.Y - R); Cy <= FMath::FloorToInt32(Pos.Y + R); ++Cy)
		{
			for (int32 Cx = FMath::FloorToInt32(Pos.X - R); Cx <= FMath::FloorToInt32(Pos.X + R); ++Cx)
			{
				const int32 Lx = Cx - OX, Ly = Cy - OY;
				if (Lx < 0 || Ly < 0 || Lx >= NX || Ly >= NY) { continue; }
				if (FVector2D::DistSquared(FVector2D(Cx + 0.5, Cy + 0.5), Pos) <= R * R) { Flag[Ly * NX + Lx] |= Bits; }
			}
		}
	};
	struct FRawDoor { FWbLifeDoor Door; int32 Object; FVector2D Pos, Local, Normal; double Bearing; bool bOk; };
	TArray<FRawDoor> RawDoors;
	struct FBridge { FVector2D Pos; double Bearing; FVector W, E; };
	TArray<FBridge> Footbridges;
	int32 ObjectIndex = -1;
	for (const FWbMapObject& O : Map.Objects)
	{
		++ObjectIndex;
		if (Far(O)) { continue; }
		const FString Id = O.Asset.ToString();
		const FWbAssetInfo* Info = Assets.Resolve(O.Asset);
		const bool bBounds = Info && Info->BoundsM.IsValid;
		const FVector2D Min = bBounds ? FVector2D(Info->BoundsM.Min.X, Info->BoundsM.Min.Y) * O.Scale : FVector2D(-0.5, -0.5);
		const FVector2D Max = bBounds ? FVector2D(Info->BoundsM.Max.X, Info->BoundsM.Max.Y) * O.Scale : FVector2D(0.5, 0.5);
		if (Id.StartsWith(TEXT("person_")) || Id.StartsWith(TEXT("animal_")) || Id.StartsWith(TEXT("bridge_road")) || Id.Contains(TEXT("crossing_deck"))
			|| Id.StartsWith(TEXT("lily")) || Id.StartsWith(TEXT("reeds")) || Id.Contains(TEXT("jetty")) || Id.Contains(TEXT("rowboat")) || Id.Contains(TEXT("punt")))
		{
			continue;
		}
		if (Id.StartsWith(TEXT("hedge")) || Id.Contains(TEXT("fence")) || Id.Contains(TEXT("wall")) || Id.Contains(TEXT("_gate")))
		{
			continue;       // boundaries: the ground's barrier field has them, exactly
		}
		if (bThingsMove && Id.Contains(TEXT("luggage_trolley"))) { continue; }
		if (Id.StartsWith(TEXT("tree_"))) { BlockDisc(O.Pos, 0.75, Blocked | Soft); continue; }
		if (Id.StartsWith(TEXT("bush_"))) { BlockDisc(O.Pos, 1.0, Blocked | Soft); continue; }
		if (Id.StartsWith(TEXT("footbridge")))
		{
			const FVector* W = Info ? Info->Anchors.Find(TEXT("stair_foot_w")) : nullptr;
			const FVector* E = Info ? Info->Anchors.Find(TEXT("stair_foot_e")) : nullptr;
			if (W && E)
			{
				Footbridges.Add({ O.Pos, double(O.Bearing), *W, *E });
				// The flights stand on the back of the platforms; their feet stay free.
				for (const FVector* Foot : { W, E })
				{
					BlockBox(O.Pos, O.Bearing, FVector2D(Foot->X - 0.65, Foot->Y + 0.5), FVector2D(Foot->X + 0.65, Max.Y), Blocked);
				}
			}
			continue;
		}
		if (O.FootW > 0)
		{
			// A building: the ground's building field blocks it. Its doors are where people come and go.
			uint8 Kind = 255;
			if (Id.StartsWith(TEXT("house_"))) { Kind = 0; }
			else if (Id.StartsWith(TEXT("shop_"))) { Kind = 1; }
			else if (Id.StartsWith(TEXT("inn_"))) { Kind = 2; }
			else if (Id.StartsWith(TEXT("church_"))) { Kind = 3; }
			else if (Id.StartsWith(TEXT("school_"))) { Kind = 4; }
			else if (Id.StartsWith(TEXT("smithy_"))) { Kind = 5; }
			else if (Id.StartsWith(TEXT("station_building"))) { Kind = 6; }
			else if (Id.StartsWith(TEXT("farmhouse")) || Id.StartsWith(TEXT("barn")) || Id.StartsWith(TEXT("windmill"))) { Kind = 7; }
			if (Kind == 255 || !bBounds) { continue; }
			TArray<FVector> Anchors;
			for (const auto& Pair : Info->Anchors) { if (Pair.Key.ToString().StartsWith(TEXT("door"))) { Anchors.Add(Pair.Value); } }
			if (Anchors.Num() == 0) { Anchors.Add(FVector((Min.X + Max.X) * 0.5, Min.Y, 0.0)); }      // the middle of the front
			for (const FVector& A : Anchors)
			{
				// Which wall the door is in: the nearest face of the bounds.
				const double Dist[4] = { FMath::Abs(A.Y - Min.Y), FMath::Abs(A.Y - Max.Y), FMath::Abs(A.X - Min.X), FMath::Abs(A.X - Max.X) };
				int32 Face = 0;
				for (int32 I = 1; I < 4; ++I) { if (Dist[I] < Dist[Face]) { Face = I; } }
				const FVector2D Normal = Face == 0 ? FVector2D(0, -1) : Face == 1 ? FVector2D(0, 1) : Face == 2 ? FVector2D(-1, 0) : FVector2D(1, 0);
				const FVector2D Local(A.X, A.Y);
				FRawDoor R;
				R.Object = ObjectIndex;
				R.Pos = O.Pos; R.Bearing = O.Bearing; R.Local = Local; R.Normal = Normal; R.bOk = false;
				R.Door.In = ObjectToMap(O.Pos, O.Bearing, Local - Normal * 0.25);
				R.Door.Out = ObjectToMap(O.Pos, O.Bearing, Local + Normal * 1.1);
				const FVector2D Dir = (R.Door.Out - R.Door.In).GetSafeNormal();
				R.Door.YawOut = FMath::Atan2(Dir.X, Dir.Y);
				R.Door.Building = O.Asset;
				R.Door.Centre = O.Pos;
				R.Door.Kind = Kind;
				R.Door.bPlatformSide = A.Z > 1.0;
				RawDoors.Add(R);
			}
			continue;
		}
		if (!bBounds) { continue; }
		// Everything else that stands on the ground: a lamp post, a bench, a cart, a pile of sacks, a rock.
		const FVector2D Size = Max - Min;
		// A platform is two cells wide: a trolley or a bench on it takes its own cell and no more, or it would
		// cut the platform in two for everybody who walks it.
		if (Lift(O.Pos.X, O.Pos.Y) > 0.8) { BlockDisc(O.Pos, 0.45, Blocked); continue; }
		if (Size.X < 0.9 && Size.Y < 0.9) { BlockDisc(O.Pos, 0.55, Blocked | Soft); }
		else { BlockBox(O.Pos, O.Bearing, Min - FVector2D(0.3, 0.3), Max + FVector2D(0.3, 0.3), Blocked | Soft); }
	}

	// Doors: the standing place outside must be reachable ground.
	for (FRawDoor& R : RawDoors)
	{
		// Straight out of the door until there is somewhere to stand: on the platform for a door that opens onto
		// one (the building's canopy stands over the back of it), on the ground for any other.
		for (const double D : { 1.1, 1.6, 2.2, 2.8, 3.4, 4.0 })
		{
			const FVector2D P = ObjectToMap(R.Pos, R.Bearing, R.Local + R.Normal * D);
			if (Free(P.X, P.Y) && (Lift(P.X, P.Y) > 0.8) == R.Door.bPlatformSide) { R.Door.Out = P; R.bOk = true; break; }
		}
		if (!R.bOk && !R.Door.bPlatformSide)
		{
			FVector2D Out = R.Door.Out;
			if (NearestFree(Out, 2.5)) { R.Door.Out = Out; R.bOk = true; }
		}
		// big maps: a door beyond the grid's window cannot be checked here; it is kept, a step out of the door.
		if (!R.bOk && CellOf(R.Pos.X, R.Pos.Y) < 0) { R.Door.Out = ObjectToMap(R.Pos, R.Bearing, R.Local + R.Normal * 1.6); R.bOk = true; }
		if (R.bOk) { Doors.Add(R.Door); }
	}
	// Through a building with a door on either side (the station: the forecourt and the platform).
	for (int32 I = 0; I < RawDoors.Num(); ++I)
	{
		for (int32 J = I + 1; J < RawDoors.Num(); ++J)
		{
			if (RawDoors[I].Object != RawDoors[J].Object || RawDoors[I].Door.bPlatformSide == RawDoors[J].Door.bPlatformSide || !RawDoors[I].bOk || !RawDoors[J].bOk) { continue; }
			FWbLifeLink L;
			L.A = RawDoors[I].Door.Out; L.B = RawDoors[J].Door.Out;
			L.Length = FVector2D::Distance(L.A, L.B) + 6.0;
			L.Seconds = 5.0;
			Links.Add(L);
		}
	}
	// Over the footbridge: up one flight, across, down the other.
	for (const FBridge& Fb : Footbridges)
	{
		const double Base = GroundZ(Fb.Pos.X, Fb.Pos.Y);
		const double DeckZ = 5.5, TopY = 1.7, DeckY = 2.57;
		const FVector Local[6] = { FVector(Fb.W.X, Fb.W.Y, Fb.W.Z), FVector(Fb.W.X, TopY, DeckZ), FVector(Fb.W.X, DeckY, DeckZ),
			FVector(Fb.E.X, DeckY, DeckZ), FVector(Fb.E.X, TopY, DeckZ), FVector(Fb.E.X, Fb.E.Y, Fb.E.Z) };
		FWbLifeLink L;
		for (const FVector& P : Local)
		{
			const FVector2D M = ObjectToMap(Fb.Pos, Fb.Bearing, FVector2D(P.X, P.Y));
			L.Points.Add(FVector(M.X, M.Y, Base + P.Z));
		}
		for (int32 I = 1; I < L.Points.Num(); ++I) { L.Length += FVector::Dist(L.Points[I - 1], L.Points[I]); }
		L.A = ObjectToMap(Fb.Pos, Fb.Bearing, FVector2D(Fb.W.X, Fb.W.Y - 0.6));
		L.B = ObjectToMap(Fb.Pos, Fb.Bearing, FVector2D(Fb.E.X, Fb.E.Y - 0.6));
		if (!NearestFree(L.A, 2.0) || !NearestFree(L.B, 2.0)) { continue; }
		Links.Add(L);
	}
	if (bKeepPlaces) { Links = MoveTemp(KeptLinks); Doors = MoveTemp(KeptDoors); Platforms = MoveTemp(KeptPlatforms); }
	for (int32 I = 0; I < Links.Num(); ++I)
	{
		Links[I].CellA = CellOf(Links[I].A.X, Links[I].A.Y);
		Links[I].CellB = CellOf(Links[I].B.X, Links[I].B.Y);
		if (Links[I].CellA < 0 || Links[I].CellB < 0) { continue; }   // big maps: an end outside the grid's window
		CellLinks.Add(Links[I].CellA, I);
		CellLinks.Add(Links[I].CellB, I);
	}
	G.SetNumUninitialized(NX * NY);
	Parent.SetNumUninitialized(NX * NY);
	Stamp.Init(0, NX * NY);
	int32 Walkable = 0;
	for (const uint8 F : Flag) { Walkable += (F & Blocked) ? 0 : 1; }
	UE_LOG(LogWb, Display, TEXT("LogWb: life: world %dx%d m, %d%% walkable, %d platform runs, %d decks, %d doors, %d links (footbridges %d), %.0f ms"),
		NX, NY, Walkable * 100 / FMath::Max(NX * NY, 1), Platforms.Num(), Decks.Num(), Doors.Num(), Links.Num(), Footbridges.Num(), (FPlatformTime::Seconds() - T0) * 1000.0);
}

void FWbLifeWorld::AddObstacle(const FVector2D& Pos, double Radius)
{
	for (int32 Cy = FMath::FloorToInt32(Pos.Y - Radius); Cy <= FMath::FloorToInt32(Pos.Y + Radius); ++Cy)
	{
		for (int32 Cx = FMath::FloorToInt32(Pos.X - Radius); Cx <= FMath::FloorToInt32(Pos.X + Radius); ++Cx)
		{
			const int32 Lx = Cx - OX, Ly = Cy - OY;
			if (Lx < 0 || Ly < 0 || Lx >= NX || Ly >= NY) { continue; }
			if (FVector2D::DistSquared(FVector2D(Cx + 0.5, Cy + 0.5), Pos) <= Radius * Radius) { Flag[Ly * NX + Lx] |= Blocked | Soft; }
		}
	}
}

void FWbLifeWorld::TempBlock(const TArray<FVector3d>& Discs)
{
	for (const FVector3d& D : Discs)
	{
		for (int32 Cy = FMath::FloorToInt32(D.Y - D.Z); Cy <= FMath::FloorToInt32(D.Y + D.Z); ++Cy)
		{
			for (int32 Cx = FMath::FloorToInt32(D.X - D.Z); Cx <= FMath::FloorToInt32(D.X + D.Z); ++Cx)
			{
				const int32 Lx = Cx - OX, Ly = Cy - OY;
				if (Lx < 0 || Ly < 0 || Lx >= NX || Ly >= NY || FVector2D::DistSquared(FVector2D(Cx + 0.5, Cy + 0.5), FVector2D(D.X, D.Y)) > D.Z * D.Z) { continue; }
				Saved.Emplace(Ly * NX + Lx, Flag[Ly * NX + Lx]);
				Flag[Ly * NX + Lx] |= Blocked | Tight;
			}
		}
	}
}

void FWbLifeWorld::TempClear()
{
	for (int32 I = Saved.Num() - 1; I >= 0; --I) { Flag[Saved[I].Key] = Saved[I].Value; }
	Saved.Reset();
}

void FWbLifeWorld::MarkTight()
{
	for (uint8& F : Flag) { F &= ~uint8(Tight); }
	for (int32 Cy = 0; Cy < NY; ++Cy)
	{
		for (int32 Cx = 0; Cx < NX; ++Cx)
		{
			if ((Flag[Cy * NX + Cx] & Blocked) == 0) { continue; }
			for (int32 Dy = -1; Dy <= 1; ++Dy)
			{
				for (int32 Dx = -1; Dx <= 1; ++Dx)
				{
					const int32 X = Cx + Dx, Y = Cy + Dy;
					if (X >= 0 && Y >= 0 && X < NX && Y < NY) { Flag[Y * NX + X] |= Tight; }
				}
			}
		}
	}
}

bool FWbLifeWorld::NearestFree(FVector2D& InOut, double MaxR) const
{
	if ((Flags(InOut.X, InOut.Y) & Avoid) == 0) { return true; }
	const int32 Cx = FMath::FloorToInt32(InOut.X) - OX, Cy = FMath::FloorToInt32(InOut.Y) - OY, R = FMath::CeilToInt32(MaxR);
	double Best = MaxR * MaxR;
	bool bFound = false;
	FVector2D Out = InOut;
	const double Level = Lift(InOut.X, InOut.Y);
	for (int32 Dy = -R; Dy <= R; ++Dy)
	{
		for (int32 Dx = -R; Dx <= R; ++Dx)
		{
			const int32 X = Cx + Dx, Y = Cy + Dy;
			if (X < 0 || Y < 0 || X >= NX || Y >= NY || (Flag[Y * NX + X] & Avoid)) { continue; }
			if (FMath::Abs(CellLift[Y * NX + X] - Level) > 0.5) { continue; }      // not down off the platform
			const FVector2D P(X + OX + 0.5, Y + OY + 0.5);
			const double D = FVector2D::DistSquared(P, InOut);
			if (D < Best) { Best = D; Out = P; bFound = true; }
		}
	}
	if (bFound) { InOut = Out; }
	return bFound;
}

bool FWbLifeWorld::Clear(const FVector2D& A, const FVector2D& B, int32 MaxCost) const
{
	const double Len = FVector2D::Distance(A, B);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Len / 0.4));
	float Last = -1000.0f;
	for (int32 I = 0; I <= Steps; ++I)
	{
		const FVector2D P = FMath::Lerp(A, B, double(I) / Steps);
		const int32 C = CellOf(P.X, P.Y);
		if (C < 0 || (Flag[C] & Avoid) || Cost[C] > MaxCost) { return false; }
		if (Last > -999.0f && FMath::Abs(CellLift[C] - Last) > MaxStep) { return false; }
		Last = CellLift[C];
	}
	return true;
}

bool FWbLifeWorld::Step(int32 From, int32 To) const
{
	return (Flag[To] & Avoid) == 0 && FMath::Abs(CellLift[To] - CellLift[From]) <= MaxStep;
}

bool FWbLifeWorld::FindPath(const FVector2D& From, const FVector2D& To, TArray<FWbLifePathPoint>& Out, double* OutLength, bool bWide)
{
	Out.Reset();
	if (NX == 0) { return false; }
	const double T0 = FPlatformTime::Seconds();
	FVector2D S = From, E = To;
	// A cart needs room on either side: it keeps a cell clear of everything that stands.
	TGuardValue<uint8> Guard(Avoid, bWide ? uint8(Blocked | Tight) : uint8(Blocked));
	if (!NearestFree(S, bWide ? 5.0 : 3.0) || !NearestFree(E, bWide ? 5.0 : 3.0)) { return false; }
	const int32 Start = CellOf(S.X, S.Y), Goal = CellOf(E.X, E.Y);
	++SearchId;
	++Searches;
	const int32 Gx = Goal % NX, Gy = Goal / NX;
	const auto H = [this, Gx, Gy](int32 C)
	{
		const int32 Dx = FMath::Abs(C % NX - Gx), Dy = FMath::Abs(C / NX - Gy);
		return 1.12f * (float(FMath::Max(Dx, Dy)) + 0.4142f * float(FMath::Min(Dx, Dy)));
	};
	struct FOpen { float F; int32 C; bool operator<(const FOpen& O) const { return F < O.F; } };
	TArray<FOpen> Open;
	Open.Reserve(4096);
	G[Start] = 0.0f; Parent[Start] = -1; Stamp[Start] = SearchId;
	Open.HeapPush({ H(Start), Start });
	static const int32 Dxs[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, Dys[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	bool bFound = false;
	int32 Expanded = 0;
	while (Open.Num() > 0 && Expanded < 200000)
	{
		FOpen Top;
		Open.HeapPop(Top, EAllowShrinking::No);
		const int32 C = Top.C;
		if (Top.F > G[C] + H(C) + 0.01f) { continue; }      // an old entry
		if (C == Goal) { bFound = true; break; }
		++Expanded;
		const int32 Cx = C % NX, Cy = C / NX;
		for (int32 D = 0; D < 8; ++D)
		{
			const int32 X = Cx + Dxs[D], Y = Cy + Dys[D];
			if (X < 0 || Y < 0 || X >= NX || Y >= NY) { continue; }
			const int32 N = Y * NX + X;
			if (!Step(C, N)) { continue; }
			if (D >= 4 && (!Step(C, Cy * NX + X) || !Step(C, Y * NX + Cx))) { continue; }      // no cutting a corner
			const float W = (D >= 4 ? 1.4142f : 1.0f) * float(Cost[C] + Cost[N]) * 0.05f;
			const float New = G[C] + W;
			if (Stamp[N] != SearchId || New < G[N] - 1e-4f)
			{
				Stamp[N] = SearchId; G[N] = New; Parent[N] = C;
				Open.HeapPush({ New + H(N), N });
			}
		}
		for (auto It = CellLinks.CreateConstKeyIterator(C); It; ++It)
		{
			const FWbLifeLink& L = Links[It.Value()];
			const int32 N = L.CellA == C ? L.CellB : L.CellA;
			const float New = G[C] + float(L.Length) * 1.3f + 4.0f;
			if (Stamp[N] != SearchId || New < G[N] - 1e-4f)
			{
				Stamp[N] = SearchId; G[N] = New; Parent[N] = C;
				Open.HeapPush({ New + H(N), N });
			}
		}
	}
	SearchMs += (FPlatformTime::Seconds() - T0) * 1000.0;
	if (!bFound) { return false; }

	// The cells, goal to start; a jump between cells that are not neighbours is a link.
	TArray<int32> Cells;
	for (int32 C = Goal; C >= 0; C = Parent[C]) { Cells.Add(C); }
	Algo::Reverse(Cells);
	TArray<FWbLifePathPoint> Raw;
	TArray<uint8> RawCost;
	for (int32 I = 0; I < Cells.Num(); ++I)
	{
		FWbLifePathPoint P;
		P.P = FVector2D(Cells[I] % NX + OX + 0.5, Cells[I] / NX + OY + 0.5);
		if (I + 1 < Cells.Num())
		{
			const int32 A = Cells[I], B = Cells[I + 1];
			if (FMath::Abs(A % NX - B % NX) > 1 || FMath::Abs(A / NX - B / NX) > 1 || !Step(A, B))
			{
				for (auto It = CellLinks.CreateConstKeyIterator(A); It; ++It)
				{
					const FWbLifeLink& L = Links[It.Value()];
					if ((L.CellA == A && L.CellB == B) || (L.CellB == A && L.CellA == B)) { P.Link = It.Value(); P.bReverse = L.CellB == A; break; }
				}
			}
		}
		Raw.Add(P);
		RawCost.Add(Cost[Cells[I]]);
	}
	if (Raw.Num() > 0) { Raw[0].P = Raw[0].Link >= 0 ? Raw[0].P : S; Raw.Last().P = E; }
	// Straighten: as far ahead as a straight walk stays free and on ground no dearer than the route chose.
	int32 I = 0;
	Out.Add(Raw[0]);
	while (I < Raw.Num() - 1)
	{
		if (Raw[I].Link >= 0) { ++I; Out.Add(Raw[I]); continue; }      // the far end of the link
		int32 Best = I + 1, MaxCost = RawCost[I];
		for (int32 J = I + 1; J < Raw.Num() && J <= I + 60; ++J)
		{
			MaxCost = FMath::Max<int32>(MaxCost, RawCost[J]);
			if (Clear(Raw[I].P, Raw[J].P, MaxCost + 3)) { Best = J; }
			if (Raw[J].Link >= 0) { break; }
		}
		I = Best;
		Out.Add(Raw[I]);
	}
	// Link ends are stood on exactly.
	for (int32 K = 0; K < Out.Num(); ++K)
	{
		if (Out[K].Link >= 0)
		{
			const FWbLifeLink& L = Links[Out[K].Link];
			Out[K].P = Out[K].bReverse ? L.B : L.A;
			if (K + 1 < Out.Num()) { Out[K + 1].P = Out[K].bReverse ? L.A : L.B; }
		}
	}
	if (OutLength)
	{
		*OutLength = 0.0;
		for (int32 K = 1; K < Out.Num(); ++K) { *OutLength += Out[K - 1].Link >= 0 ? Links[Out[K - 1].Link].Length : FVector2D::Distance(Out[K - 1].P, Out[K].P); }
	}
	return Out.Num() >= 1;
}
