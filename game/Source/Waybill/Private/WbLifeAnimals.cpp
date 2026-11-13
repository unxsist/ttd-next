// Ambient life: herds in their fields, ducks on their water, birds over the land.
#include "WbLife.h"
#include "WbLifeShared.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbGround.h"
#include "WbTerrain.h"
#include "WbTune.h"

using namespace WbLife;

namespace
{
	enum : uint8 { Cattle = 0, Sheep = 1, Horses = 2 };

	struct FHabit
	{
		double Reach;        // how far from the middle of the herd an animal is content to be
		double StepMin, StepMax;
		double Turn;         // radians a second
		float Move;          // the chance that, done with what it does, it moves on
		float Lie;
		double DriftMin, DriftMax;
	};
	const FHabit Habits[3] =
	{
		{ 24.0, 1.5, 6.5, 1.3f, 0.50f, 0.10f, 70.0, 170.0 },     // cattle: spread wide, in no hurry
		{ 8.0, 1.5, 7.0, 2.2f, 0.62f, 0.07f, 40.0, 110.0 },      // sheep: keep together, always nibbling on
		{ 30.0, 2.5, 11.0, 1.8f, 0.48f, 0.02f, 60.0, 150.0 },    // horses
	};
}

// A field is found from the animal that stands in it: the parcel it stands on (worked ground: a pasture is
// ring-fenced as one parcel), or the open ground about it, less water, track, buildings, fences and the map's edge.
void AWbLife::BuildHerds()
{
	const FWbMapData& Map = Terrain->GetLand().GetMap();
	TArray<FVector2D> Teams;
	for (const FWbMapObject& O : Map.Objects)
	{
		const FString Id = O.Asset.ToString();
		if (Id.Contains(TEXT("_cart")) || Id.Contains(TEXT("wagon")) || Id.Contains(TEXT("carriage")) || Id.Contains(TEXT("plough"))) { Teams.Add(O.Pos); }
	}
	const auto KindAt = [&Map](const FVector2D& P)
	{
		return Map.Ground[Map.TileIndex(FMath::Clamp(int32(P.X / 8.0), 0, Map.W - 1), FMath::Clamp(int32(P.Y / 8.0), 0, Map.H - 1))];
	};
	const auto Species = [](const FString& Id) -> uint8 { return Id.Contains(TEXT("sheep")) ? Sheep : Id.Contains(TEXT("horse")) ? Horses : Cattle; };
	for (int32 I = 0; I < Agents.Num(); ++I)
	{
		FAgent& A = Agents[I];
		if (A.Role != ERole::Herd) { continue; }
		const FString Id = A.Placed.ToString();
		const uint8 Ground = KindAt(A.Home);
		bool bTied = Ground == uint8(EWbGround::RoadCobble) || Ground == uint8(EWbGround::Paving) || Ground == uint8(EWbGround::LaneDirt) || Ground == uint8(EWbGround::Gravel);
		if (Species(Id) == Horses) { for (const FVector2D& T : Teams) { if (FVector2D::DistSquared(T, A.Home) < 3.8 * 3.8) { bTied = true; break; } } }
		if (bTied || !Render.Kind(A.Kind).Has(EWbClip::Walk)) { A.Role = ERole::Tethered; A.StandClip = EWbClip::Idle; }
	}
	for (int32 I = 0; I < Agents.Num(); ++I)
	{
		FAgent& Seed = Agents[I];
		if (Seed.Role != ERole::Herd || Seed.Group >= 0) { continue; }
		FVector2D From = Seed.Home;
		if (!World.StockFree(From.X, From.Y))
		{
			// At the water's edge or against the rails: its field begins a step away.
			bool bFound = false;
			for (int32 R = 1; R <= 6 && !bFound; ++R)
			{
				for (int32 K = 0; K < 12 && !bFound; ++K)
				{
					const FVector2D P = Seed.Home + Heading(K * UE_DOUBLE_TWO_PI / 12.0) * double(R);
					if (World.StockFree(P.X, P.Y)) { From = P; bFound = true; }
				}
			}
			if (!bFound) { Seed.Role = ERole::Tethered; continue; }
		}
		const uint8 Ground = KindAt(From);
		const bool bParcel = Ground == uint8(EWbGround::Pasture) || (Ground >= uint8(EWbGround::FieldCereal) && Ground <= uint8(EWbGround::FieldPloughed));
		const uint32 Key = World.ParcelKey(From.X, From.Y);
		const double Reach = bParcel ? 150.0 : 42.0;
		FHerd Herd;
		Herd.Species = Species(Seed.Placed.ToString());
		Herd.Rng = Seed.Seed | 1u;
		// Flood the field from where it stands.
		TSet<int32> Seen;
		TArray<FIntPoint> Queue;
		const FIntPoint Start(FMath::FloorToInt32(From.X), FMath::FloorToInt32(From.Y));
		Queue.Add(Start);
		Seen.Add(Start.Y * 65536 + Start.X);
		FIntPoint Lo = Start, Hi = Start;
		for (int32 Head = 0; Head < Queue.Num() && Queue.Num() < 60000; ++Head)
		{
			const FIntPoint C = Queue[Head];
			Lo = FIntPoint(FMath::Min(Lo.X, C.X), FMath::Min(Lo.Y, C.Y));
			Hi = FIntPoint(FMath::Max(Hi.X, C.X), FMath::Max(Hi.Y, C.Y));
			static const FIntPoint Dirs[4] = { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) };
			for (const FIntPoint& D : Dirs)
			{
				const FIntPoint N = C + D;
				const int32 Id = N.Y * 65536 + N.X;
				if (Seen.Contains(Id)) { continue; }
				const double X = N.X + 0.5, Y = N.Y + 0.5;
				if (!World.StockFree(X, Y) || FVector2D::DistSquared(FVector2D(X, Y), From) > Reach * Reach) { continue; }
				if (bParcel && World.ParcelKey(X, Y) != Key) { continue; }
				Seen.Add(Id);
				Queue.Add(N);
			}
		}
		Herd.X0 = Lo.X; Herd.Y0 = Lo.Y; Herd.W = Hi.X - Lo.X + 1; Herd.H = Hi.Y - Lo.Y + 1;
		Herd.Field.Init(false, Herd.W * Herd.H);
		for (const FIntPoint& C : Queue) { Herd.Field[(C.Y - Herd.Y0) * Herd.W + (C.X - Herd.X0)] = true; }
		Herd.Cells = MoveTemp(Queue);
		const int32 HerdIndex = Herds.Num();
		FVector2D Sum = FVector2D::ZeroVector;
		for (int32 J = I; J < Agents.Num(); ++J)
		{
			FAgent& B = Agents[J];
			if (B.Role != ERole::Herd || B.Group >= 0 || Species(B.Placed.ToString()) != Herd.Species) { continue; }
			bool bIn = Herd.In(B.Home.X, B.Home.Y);
			for (int32 K = 0; K < 8 && !bIn; ++K) { const FVector2D P = B.Home + Heading(K * UE_DOUBLE_PI / 4.0) * 4.0; bIn = Herd.In(P.X, P.Y); }
			if (!bIn && J != I) { continue; }
			B.Group = HerdIndex;
			B.Stage = 0;
			B.StandClip = EWbClip::Graze;
			B.Timer = Range(B.Rng, 1.0, 30.0);
			B.Cruise = FMath::Max(double(Render.Kind(B.Kind).NaturalSpeed(EWbClip::Walk)), 0.3);
			Herd.Members.Add(J);
			Sum += B.Home;
		}
		if (Herd.Species == Horses)
		{
			// The map has one horse for cart and paddock alike; the one at grass is the artist's grazing horse.
			for (const int32 M : Herd.Members)
			{
				if (!Render.Kind(Agents[M].Kind).Has(EWbClip::Graze) && Recast(Agents[M], TEXT("animal_horse_c"))) { Agents[M].Cruise = FMath::Max(double(Render.Kind(Agents[M].Kind).NaturalSpeed(EWbClip::Walk)), 0.3); }
			}
		}
		Herd.Centre = Herd.Drift = Sum / FMath::Max(Herd.Members.Num(), 1);
		Herd.DriftLeft = Range(Herd.Rng, 15.0, 50.0);
		UE_LOG(LogWb, Display, TEXT("LogWb: life: herd %d: %d %s round (%.0f, %.0f), a field of %d square metres (%s)"), HerdIndex, Herd.Members.Num(),
			Herd.Species == Sheep ? TEXT("sheep") : Herd.Species == Horses ? TEXT("horses") : TEXT("cattle"), Herd.Centre.X, Herd.Centre.Y, Herd.Cells.Num(), bParcel ? TEXT("its parcel") : TEXT("open ground"));
		Herds.Add(MoveTemp(Herd));
	}
}

// The herd as a whole: where its middle is, and the part of the field it is slowly making for.
void AWbLife::StepHerds(double Dt)
{
	for (FHerd& H : Herds)
	{
		if (H.Members.Num() == 0 || H.Cells.Num() == 0) { continue; }
		FVector2D Sum = FVector2D::ZeroVector;
		for (const int32 M : H.Members) { Sum += Agents[M].Now.Pos; }
		H.Centre = Sum / H.Members.Num();
		H.DriftLeft -= Dt;
		if (H.DriftLeft > 0.0) { continue; }
		const FHabit& Habit = Habits[H.Species];
		H.DriftLeft = Range(H.Rng, Habit.DriftMin, Habit.DriftMax);
		for (int32 Try = 0; Try < 10; ++Try)
		{
			const FIntPoint C = H.Cells[FMath::Min(int32(Rand01(H.Rng) * H.Cells.Num()), H.Cells.Num() - 1)];
			const FVector2D P(C.X + 0.5, C.Y + 0.5);
			const double D = FVector2D::Distance(P, H.Centre);
			if (D > 12.0 && D < 70.0) { H.Drift = P; break; }
		}
	}
}

// One animal: head down most of the time; a step or a few; head up for a look; a walk back to the others
// when it has strayed; now and then it lies down. All on its own timing.
void AWbLife::StepHerdAnimal(FAgent& A, int32 Index, FHerd& Herd, double Dt)
{
	const FWbLifeKind& K = Render.Kind(A.Kind);
	const FHabit& Habit = Habits[Herd.Species];
	if (A.Stage == 1)
	{
		// A bout of walking toward Goal. Four legs do not turn on the spot: it walks a curve.
		const FVector2D Delta = A.Goal - A.Now.Pos;
		const double Dist = Delta.Size();
		A.Timer -= Dt;
		bool bStop = Dist < 0.35 || A.Timer <= 0.0;
		if (!bStop)
		{
			const double Err = WrapPi(YawOf(Delta) - A.Now.Yaw);
			A.Now.Yaw = WrapPi(A.Now.Yaw + FMath::Clamp(Err, -Habit.Turn * Dt, Habit.Turn * Dt));
			const double Wish = A.Cruise * (A.MoveClip == EWbClip::Trot ? 1.0 : 0.85) * (FMath::Abs(Err) > 1.0 ? 0.55 : 1.0);
			A.Speed += FMath::Clamp(FMath::Min(Wish, FMath::Max(0.3, Dist * 1.2)) - A.Speed, -1.5 * Dt, 1.0 * Dt);
			const double Move = A.Speed * Dt;
			const FVector2D Next = A.Now.Pos + Heading(A.Now.Yaw) * Move;
			// Never out of the field (unless it is on its way in), never through a neighbour.
			bool bFree = Herd.In(Next.X, Next.Y) || !Herd.In(A.Now.Pos.X, A.Now.Pos.Y);
			for (const int32 M : Herd.Members)
			{
				if (M == Index || !bFree) { continue; }
				const FVector2D To = Agents[M].Now.Pos - Next;
				if (To.SizeSquared() < 1.5 * 1.5 && FVector2D::DotProduct(To, Heading(A.Now.Yaw)) > 0.0) { bFree = false; }
			}
			if (bFree)
			{
				A.Now.Pos = Next;
				A.Now.Z = World.GroundZ(Next.X, Next.Y);
				Stride(A, Move, Dt);
			}
			else { bStop = true; }
		}
		if (bStop)
		{
			A.Stage = 0;
			A.MoveClip = EWbClip::Walk;
			StopAt(A, Range(A.Rng, 6.0, 32.0), Rand01(A.Rng) < 0.8f ? EWbClip::Graze : EWbClip::Idle);
		}
		return;
	}
	if (!Stand(A, Dt)) { return; }
	const bool bWasLying = A.StandClip == EWbClip::Lie;
	if (bWasLying) { StopAt(A, Range(A.Rng, 3.0, 7.0), EWbClip::Idle); return; }      // up first, then a look round
	const FVector2D ToCentre = Herd.Centre - A.Now.Pos, ToDrift = Herd.Drift - A.Now.Pos;
	const double FromCentre = ToCentre.Size();
	const bool bStrayed = FromCentre > Habit.Reach || !Herd.In(A.Now.Pos.X, A.Now.Pos.Y);
	if (bStrayed || Rand01(A.Rng) < Habit.Move)
	{
		const bool bFar = Rand01(A.Rng) < (Herd.Species == Horses ? 0.10f : 0.03f);
		for (int32 Try = 0; Try < 6; ++Try)
		{
			const FVector2D Random = Heading(Range(A.Rng, 0.0, UE_DOUBLE_TWO_PI));
			FVector2D Dir = Random * (bStrayed ? 0.3 : 0.75);
			if (ToDrift.Size() > 6.0) { Dir += ToDrift.GetSafeNormal() * (Herd.Species == Sheep ? 0.8 : 0.55); }
			if (FromCentre > Habit.Reach * 0.5) { Dir += ToCentre.GetSafeNormal() * (bStrayed ? 1.4 : 0.6); }
			// A grazing animal mostly goes on the way it faces.
			Dir += Heading(A.Now.Yaw) * 0.5;
			Dir = Dir.GetSafeNormal();
			const double Far = bFar ? Range(A.Rng, 12.0, 30.0) : Range(A.Rng, Habit.StepMin, Habit.StepMax);
			const FVector2D Goal = A.Now.Pos + Dir * Far;
			bool bOk = Herd.In(Goal.X, Goal.Y);
			for (double S = 1.0; S < Far && bOk; S += 1.0) { const FVector2D P = A.Now.Pos + Dir * S; bOk = Herd.In(P.X, P.Y) || !Herd.In(A.Now.Pos.X, A.Now.Pos.Y); }
			for (const int32 M : Herd.Members) { if (M != Index && bOk && FVector2D::DistSquared(Agents[M].Now.Pos, Goal) < 2.2 * 2.2) { bOk = false; } }
			if (!bOk) { continue; }
			A.Goal = Goal;
			A.Stage = 1;
			A.Do = EDo::Walk;
			A.Timer = Far / FMath::Max(A.Cruise * 0.6, 0.2) + 6.0;
			A.MoveClip = (bFar && Herd.Species == Horses && K.Has(EWbClip::Trot)) ? EWbClip::Trot : EWbClip::Walk;
			A.Cruise = FMath::Max(double(K.NaturalSpeed(A.MoveClip)), 0.3) * Range(A.Rng, 0.9, 1.08);
			return;
		}
	}
	const float R = Rand01(A.Rng);
	if (R < Habit.Lie && K.Has(EWbClip::Lie)) { StopAt(A, Range(A.Rng, 50.0, 180.0), EWbClip::Lie); }
	else if (R < Habit.Lie + 0.22f) { StopAt(A, Range(A.Rng, 3.0, 9.0), EWbClip::Idle); }
	else { StopAt(A, Range(A.Rng, 8.0, 34.0), EWbClip::Graze); }
}

void AWbLife::BuildWaterfowl()
{
	for (FAgent& A : Agents)
	{
		if (A.Role != ERole::Duck) { continue; }
		float SD = 0.0f, WZ = 0.0f;
		if (World.Shore(A.Home.X, A.Home.Y, SD, WZ)) { A.Now.Z = WZ; A.Was = A.Now; }
		A.Cruise = FMath::Max(double(Render.Kind(A.Kind).NaturalSpeed(EWbClip::Swim)), 0.0);
		if (A.Cruise <= 0.0) { A.Cruise = Range(A.Rng, 0.35, 0.55); }
		A.MoveClip = EWbClip::Swim;
		StopAt(A, Range(A.Rng, 1.0, 12.0), EWbClip::Swim);
	}
	// Hens come with a farm: a few about the door of every farmhouse and barn.
	const int32 HenKind = Render.KindOf(TEXT("animal_hen_a"));
	if (HenKind < 0 || !Render.Kind(HenKind).bVat) { return; }
	for (const FAgent& A : Agents) { if (A.Role == ERole::Hen) { return; } }       // the map has its own
	int32 Hens = 0;
	for (const FWbLifeDoor& D : World.Doors)
	{
		if (D.Kind != 7) { continue; }
		uint32 Rng = uint32(D.Out.X * 97.0 + D.Out.Y * 331.0) | 1u;
		const int32 Count = 3 + int32(Rand01(Rng) * 4.0f);
		for (int32 I = 0, Try = 0; I < Count && Try < 40; ++Try)
		{
			const FVector2D P = D.Out + Heading(D.YawOut + Range(Rng, -1.4, 1.4)) * Range(Rng, 1.5, 6.5);
			if (!World.Free(P.X, P.Y) || (World.Flags(P.X, P.Y) & (FWbLifeWorld::Road | FWbLifeWorld::Rails | FWbLifeWorld::Deck))) { continue; }
			FAgent A;
			A.Kind = HenKind;
			A.Placed = TEXT("animal_hen_a");
			A.Seed = Rng * 2654435761u + uint32(I) * 40503u;
			A.Rng = A.Seed | 1u;
			A.Scale = float(Range(A.Rng, 0.9, 1.1));
			A.Role = ERole::Hen;
			A.Home = A.Now.Pos = P;
			A.Now.Yaw = Range(A.Rng, 0.0, UE_DOUBLE_TWO_PI);
			A.Now.Z = World.SurfaceZ(P.X, P.Y);
			A.Slot = Render.Add(HenKind, A.Seed);
			A.Cruise = FMath::Max(double(Render.Kind(HenKind).NaturalSpeed(EWbClip::Walk)), 0.15);
			A.Now.Anim.Play(Render.Kind(HenKind).Resolve(EWbClip::Peck), double(Rand01(A.Rng)) * 20.0);
			A.Was = A.Now;
			StopAt(A, Range(A.Rng, 1.0, 9.0), EWbClip::Peck);
			Agents.Add(MoveTemp(A));
			++I; ++Hens;
		}
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: life: %d hens about the farm doors"), Hens);
}

// A hen: pecks, takes a few quick steps, pecks again, never far from the door she belongs to.
void AWbLife::StepHen(FAgent& A, double Dt)
{
	if (A.Stage == 1)
	{
		const FVector2D Delta = A.Goal - A.Now.Pos;
		const double Dist = Delta.Size();
		A.Timer -= Dt;
		if (Dist < 0.12 || A.Timer <= 0.0) { A.Stage = 0; StopAt(A, Range(A.Rng, 2.0, 10.0), EWbClip::Peck); return; }
		A.Now.Yaw = WrapPi(A.Now.Yaw + FMath::Clamp(WrapPi(YawOf(Delta) - A.Now.Yaw), -5.0 * Dt, 5.0 * Dt));
		A.Speed = A.Cruise;
		const double Move = FMath::Min(A.Speed * Dt, Dist);
		const FVector2D Next = A.Now.Pos + Heading(A.Now.Yaw) * Move;
		if (!World.Free(Next.X, Next.Y)) { A.Timer = 0.0; return; }
		A.Now.Pos = Next;
		A.Now.Z = World.SurfaceZ(Next.X, Next.Y);
		Stride(A, Move, Dt);
		return;
	}
	if (!Stand(A, Dt)) { return; }
	for (int32 Try = 0; Try < 5; ++Try)
	{
		const FVector2D Goal = A.Now.Pos + Heading(Range(A.Rng, 0.0, UE_DOUBLE_TWO_PI)) * Range(A.Rng, 0.4, 2.6);
		if (FVector2D::DistSquared(Goal, A.Home) > 7.0 * 7.0 || !World.Free(Goal.X, Goal.Y) || !World.Clear(A.Now.Pos, Goal)) { continue; }
		A.Goal = Goal;
		A.Stage = 1;
		A.Do = EDo::Walk;
		A.Timer = 12.0;
		return;
	}
	StopAt(A, Range(A.Rng, 2.0, 6.0), EWbClip::Peck);
}

// A duck: paddles a little way over its own stretch of water, stops, dabbles, paddles on.
void AWbLife::StepDuck(FAgent& A, int32 Index, double Dt)
{
	float SD = 0.0f, WZ = 0.0f;
	if (A.Stage == 1)
	{
		const FVector2D Delta = A.Goal - A.Now.Pos;
		const double Dist = Delta.Size();
		A.Timer -= Dt;
		if (Dist < 0.3 || A.Timer <= 0.0)
		{
			A.Stage = 0;
			StopAt(A, Range(A.Rng, 4.0, 16.0), Rand01(A.Rng) < 0.55f ? EWbClip::Dabble : EWbClip::Swim);
			return;
		}
		const double Err = WrapPi(YawOf(Delta) - A.Now.Yaw);
		A.Now.Yaw = WrapPi(A.Now.Yaw + FMath::Clamp(Err, -1.7 * Dt, 1.7 * Dt));
		A.Speed += FMath::Clamp(FMath::Min(A.Cruise, FMath::Max(0.12, Dist * 0.8)) - A.Speed, -0.6 * Dt, 0.4 * Dt);
		const double Move = A.Speed * Dt;
		const FVector2D Next = A.Now.Pos + Heading(A.Now.Yaw) * Move;
		if (World.Shore(Next.X, Next.Y, SD, WZ) && SD < -0.5f)
		{
			A.Now.Pos = Next;
			A.Now.Z = WZ;
			Stride(A, Move, Dt);
		}
		else { A.Timer = 0.0; }
		return;
	}
	// At rest it still drifts to a stop.
	if (A.Speed > 0.01)
	{
		A.Speed = FMath::Max(A.Speed - 0.25 * Dt, 0.0);
		const FVector2D Next = A.Now.Pos + Heading(A.Now.Yaw) * (A.Speed * Dt);
		if (World.Shore(Next.X, Next.Y, SD, WZ) && SD < -0.4f) { A.Now.Pos = Next; A.Now.Z = WZ; } else { A.Speed = 0.0; }
	}
	const FWbLifeKind& K = Render.Kind(A.Kind);
	PlayClip(A, A.StandClip);
	A.Now.Anim.Advance(Dt * K.Fps, Dt * K.Fps, Dt);
	A.Timer -= Dt;
	if (A.Timer > 0.0) { return; }
	for (int32 Try = 0; Try < 8; ++Try)
	{
		const FVector2D Goal = A.Now.Pos + Heading(Range(A.Rng, 0.0, UE_DOUBLE_TWO_PI) * 0.5 + A.Now.Yaw - UE_DOUBLE_HALF_PI) * Range(A.Rng, 2.0, 11.0);
		if (FVector2D::DistSquared(Goal, A.Home) > 17.0 * 17.0) { continue; }
		bool bWater = true;
		for (double S = 0.0; S <= 1.0 && bWater; S += 0.125)
		{
			const FVector2D P = FMath::Lerp(A.Now.Pos, Goal, S);
			bWater = World.Shore(P.X, P.Y, SD, WZ) && SD < -0.8f;
		}
		// Not through another duck.
		for (const FAgent& B : Agents) { if (bWater && &B != &A && B.Role == ERole::Duck && FVector2D::DistSquared(B.Now.Pos, Goal) < 1.0) { bWater = false; } }
		if (!bWater) { continue; }
		A.Goal = Goal;
		A.Stage = 1;
		A.Timer = 60.0;
		return;
	}
	A.Timer = Range(A.Rng, 2.0, 6.0);
}

// Birds are not on the map: they come with the land. Loose flocks wheel over the open fields; others sit in
// the trees by the line, out of sight, and lift when a train comes by.
void AWbLife::BuildBirds()
{
	// Rooks wheel over the fields; starlings keep to the trees by the line.
	const auto Flying = [this](const TCHAR* Id) { const int32 K = Render.KindOf(Id); return (K >= 0 && Render.Kind(K).bVat) ? K : -1; };
	int32 Wheelers = Flying(TEXT("animal_rook_a")), Roosters = Flying(TEXT("animal_starling_a"));
	if (Wheelers < 0) { Wheelers = Roosters >= 0 ? Roosters : Flying(TEXT("animal_bird_a")); }
	if (Roosters < 0) { Roosters = Wheelers; }
	if (Wheelers < 0) { return; }
	const FWbMapData& Map = Terrain->GetLand().GetMap();
	const FWbGround& Ground = Terrain->GetGround();
	uint32 Rng = MapSeed | 1u;
	const double SX = Map.SizeX(), SY = Map.SizeY();
	const int32 Wanted = FMath::Clamp(FMath::RoundToInt32(SX * SY / (190.0 * 190.0) * FWbTune::Get().F(TEXT("life.flocks"), 1.0f)), 2, 10);
	// Roosts: trees that stand a little back from the line.
	TArray<FVector2D> Roosts;
	if (Ground.IsValid())
	{
		for (const FWbMapObject& O : Map.Objects)
		{
			if (!O.Asset.ToString().StartsWith(TEXT("tree_")) || O.Asset.ToString().Contains(TEXT("apple"))) { continue; }
			const float Track = Ground.Sample(Ground.Track, O.Pos.X, O.Pos.Y, 99.0f);
			if (Track > 9.0f && Track < 15.5f && (O.Seed % 7u) == 0u) { Roosts.Add(O.Pos); }
		}
	}
	const auto AddFlock = [&](const FVector2D& Centre, int32 Count, bool bRoost)
	{
		FFlock F;
		F.Centre = F.Home = F.Tree = Centre;
		F.Rng = uint32(Centre.X * 131.0 + Centre.Y * 977.0) | 1u;
		F.Radius = bRoost ? 22.0 : Range(Rng, 30.0, 55.0);
		F.Height = bRoost ? 16.0 : Range(Rng, 22.0, 40.0);
		F.bPerched = bRoost;
		F.Left = bRoost ? 0.0 : -1.0;       // -1: never perches
		const int32 FlockIndex = Flocks.Add(F);
		const int32 Kind = bRoost ? Roosters : Wheelers;
		const double Pace = FMath::Max(double(Render.Kind(Kind).NaturalSpeed(EWbClip::Fly)), 6.0);
		for (int32 I = 0; I < Count; ++I)
		{
			FAgent A;
			A.Kind = Kind;
			A.Placed = Render.Kind(Kind).Asset;
			A.Seed = F.Rng * 2654435761u + uint32(I) * 40503u;
			A.Rng = A.Seed | 1u;
			A.Scale = float(Range(A.Rng, 0.9, 1.15));
			A.Role = ERole::Bird;
			A.Group = FlockIndex;
			A.Home = Centre;
			A.Slot = Render.Add(Kind, A.Seed);
			A.Cruise = Pace * Range(A.Rng, 0.9, 1.1);
			A.Goal = FVector2D(Range(A.Rng, 0.0, UE_DOUBLE_TWO_PI), Range(A.Rng, 0.55, 1.0));     // its place on the wheel: angle, share of the radius
			A.TalkLeft = Range(A.Rng, 0.0, 6.0);
			A.Now.Pos = Centre;
			A.Now.Z = World.GroundZ(Centre.X, Centre.Y) + F.Height;
			A.Now.bHidden = bRoost;
			A.Now.Anim.Play(Render.Kind(Kind).Resolve(EWbClip::Fly), double(Rand01(A.Rng)) * 10.0);
			A.Was = A.Now;
			Agents.Add(MoveTemp(A));
		}
	};
	int32 Made = 0;
	for (int32 Try = 0; Try < 400 && Made < Wanted; ++Try)
	{
		const FVector2D P(Range(Rng, 40.0, SX - 40.0), Range(Rng, 40.0, SY - 40.0));
		const uint8 G = Map.Ground[Map.TileIndex(int32(P.X / 8.0), int32(P.Y / 8.0))];
		const bool bOpen = G == uint8(EWbGround::Meadow) || G == uint8(EWbGround::Pasture) || (G >= uint8(EWbGround::FieldCereal) && G <= uint8(EWbGround::FieldPloughed));
		bool bApart = true;
		for (const FFlock& F : Flocks) { if (FVector2D::DistSquared(F.Home, P) < 120.0 * 120.0) { bApart = false; } }
		if (!bOpen || !bApart) { continue; }
		AddFlock(P, 5 + int32(Rand01(Rng) * 5.0f), false);
		++Made;
	}
	int32 RoostsMade = 0;
	for (const FVector2D& R : Roosts)
	{
		bool bApart = true;
		for (const FFlock& F : Flocks) { if (F.bPerched && FVector2D::DistSquared(F.Home, R) < 90.0 * 90.0) { bApart = false; } }
		if (!bApart || RoostsMade >= 8) { continue; }
		AddFlock(R, 6 + int32(Rand01(Rng) * 6.0f), true);
		++RoostsMade;
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: life: birds: %d flocks over the fields, %d roosts by the line"), Made, RoostsMade);
}

void AWbLife::StepBird(FAgent& A, int32 Index, double Dt)
{
	if (!Flocks.IsValidIndex(A.Group)) { return; }
	FFlock& F = Flocks[A.Group];
	const FWbLifeKind& K = Render.Kind(A.Kind);
	// The flock's own business is done by its first bird's turn each step (every bird of a flock has the same Home).
	const bool bLead = Index == 0 || Agents[Index - 1].Role != ERole::Bird || Agents[Index - 1].Group != A.Group;
	if (bLead)
	{
		if (F.Left >= 0.0)
		{
			// A roost: up when a train comes by, round for a while, and back into the tree.
			if (F.bPerched) { if (bTrainsKnown && TrainNear(F.Tree, 48.0)) { F.bPerched = false; F.Left = Range(F.Rng, 22.0, 38.0); F.Scare = 0.0; } }
			else { F.Left -= Dt; F.Scare += Dt; if (F.Left <= 0.0) { F.bPerched = true; F.Left = 0.0; } }
		}
		else
		{
			// A wheeling flock drifts about its home.
			F.Scare += Dt;
			const double T = F.Scare * 0.021 + double(F.Rng % 1000u);
			F.Centre = F.Home + FVector2D(FMath::Sin(T * 1.3) + 0.6 * FMath::Sin(T * 3.1 + 1.0), FMath::Cos(T * 1.1 + 0.5) + 0.6 * FMath::Sin(T * 2.7)) * 38.0;
		}
	}
	const bool bRoost = F.Left >= 0.0;
	const double TreeTop = World.GroundZ(F.Tree.X, F.Tree.Y) + 9.0;
	if (bRoost && F.bPerched)
	{
		// Home to the tree: fly in, and out of sight in the crown.
		if (A.Now.bHidden) { return; }
		const FVector To(F.Tree.X - A.Now.Pos.X, F.Tree.Y - A.Now.Pos.Y, TreeTop - A.Now.Z);
		const double Dist = To.Size();
		if (Dist < 2.5) { A.Now.bHidden = true; return; }
		const FVector Dir = To / Dist;
		const double Want = FMath::Atan2(Dir.X, Dir.Y);
		const double Turn = FMath::Clamp(WrapPi(Want - A.Now.Yaw), -1.9 * Dt, 1.9 * Dt);
		A.Now.Yaw = WrapPi(A.Now.Yaw + Turn);
		A.Now.Roll = FMath::Lerp(A.Now.Roll, float(FMath::Clamp(Turn / Dt * 0.45, -0.9, 0.9)), 0.1f);
		const double Speed = FMath::Min(A.Cruise, FMath::Max(3.0, Dist));
		A.Now.Pos += Heading(A.Now.Yaw) * (Speed * Dt);
		A.Now.Z += FMath::Clamp(TreeTop - A.Now.Z, -3.5 * Dt, 3.5 * Dt);
		PlayClip(A, EWbClip::Fly);
		A.Now.Anim.Advance(Dt * K.Fps * 1.15, Dt * K.Fps, Dt);
		return;
	}
	if (A.Now.bHidden)
	{
		// Out of the crown, one after another.
		A.TalkLeft -= Dt;
		if (F.Scare < double(A.Seed % 100u) * 0.012) { return; }
		A.Now.bHidden = false;
		A.Now.Pos = F.Tree + Heading(A.Goal.X) * 1.5;
		A.Now.Z = TreeTop;
		A.Now.Yaw = A.Goal.X;
		A.bJumped = true;
	}
	// Its place on the wheel: round the flock's middle at its own radius and height, never quite a circle.
	const FVector2D Centre = bRoost ? F.Tree : F.Centre;
	const double Radius = F.Radius * A.Goal.Y;
	A.Goal.X += A.Cruise / FMath::Max(Radius, 6.0) * Dt * ((A.Seed & 1u) ? 1.0 : -1.0) * 0.8;
	const double Wobble = FMath::Sin(A.Goal.X * 2.3 + double(A.Seed % 97u)) * 0.22;
	const FVector2D Place = Centre + Heading(A.Goal.X) * (Radius * (1.0 + Wobble));
	const double Height = World.GroundZ(Centre.X, Centre.Y) + F.Height * (0.75 + 0.5 * A.Goal.Y) + 3.0 * FMath::Sin(A.Goal.X * 1.7 + double(A.Seed % 31u));
	const FVector2D Delta = Place - A.Now.Pos;
	const double Want = YawOf(Delta);
	const double Turn = FMath::Clamp(WrapPi(Want - A.Now.Yaw), -1.6 * Dt, 1.6 * Dt);
	A.Now.Yaw = WrapPi(A.Now.Yaw + Turn);
	A.Now.Roll = FMath::Lerp(A.Now.Roll, float(FMath::Clamp(Turn / Dt * 0.5, -0.8, 0.8)), 0.08f);
	const double Climb = FMath::Clamp(Height - A.Now.Z, -2.5, 4.0);
	A.Now.Pitch = FMath::Lerp(A.Now.Pitch, float(FMath::Clamp(Climb * 0.08, -0.25, 0.35)), 0.06f);
	A.Now.Pos += Heading(A.Now.Yaw) * (A.Cruise * Dt);
	A.Now.Z += Climb * Dt;
	// Flap, then hold the wings out for a stretch.
	A.TalkLeft -= Dt;
	if (A.TalkLeft <= 0.0)
	{
		const bool bGlide = A.MoveClip != EWbClip::Glide && Climb < 1.0 && K.Has(EWbClip::Glide);
		A.MoveClip = bGlide ? EWbClip::Glide : EWbClip::Fly;
		A.TalkLeft = bGlide ? Range(A.Rng, 1.2, 3.5) : Range(A.Rng, 2.0, 6.0);
	}
	PlayClip(A, A.MoveClip);
	A.Now.Anim.Advance(Dt * K.Fps, Dt * K.Fps, Dt);
}
