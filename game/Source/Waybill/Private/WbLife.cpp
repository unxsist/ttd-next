#include "WbLife.h"
#include "WbProfile.h"
#include "Async/Async.h"
#include "WbLifeShared.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbObjects.h"
#include "WbRailSim.h"
#include "WbSimBridge.h"
#include "WbTerrain.h"
#include "WbTune.h"
#include "WbWeather.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "Misc/CommandLine.h"

using namespace WbLife;

AWbLife::AWbLife()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
	const TCHAR* Cmd = FCommandLine::Get();
	bOff = FParse::Param(Cmd, TEXT("nolife"));
	bStandIn = FParse::Param(Cmd, TEXT("lifestandin"));
}

AWbLife::~AWbLife() = default;

AWbLife* AWbLife::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		for (TActorIterator<AWbLife> It(World); It; ++It) { return *It; }
	}
	return nullptr;
}

float AWbLife::Rand01(uint32& Rng)
{
	Rng ^= Rng << 13; Rng ^= Rng >> 17; Rng ^= Rng << 5;
	return float(Rng & 0xFFFFFF) / float(0x1000000);
}

bool AWbLife::Claim(const FWbPlacement& P, double GroundZ)
{
	if (bOff) { return false; }
	const FString Id = P.Asset.ToString();
	const bool bPerson = Id.StartsWith(TEXT("person_"));
	const bool bAnimal = Id.StartsWith(TEXT("animal_"));
	const bool bThing = false;
	const bool bCart = Id.Contains(TEXT("cart_hay")) || Id.Contains(TEXT("wagon_delivery")) || Id.Contains(TEXT("carriage"));
	Render.Init(this);
	int32 Kind = Render.KindOf(P.Asset);
	const auto Animated = [this](int32 K) { return K >= 0 && Render.Kind(K).bVat; };
	// Anything else that carries vertex animation is drawn here too and plays its clip (washing in the wind).
	const bool bPlays = !bPerson && !bAnimal && !bCart && Animated(Kind);
	if (!bPerson && !bAnimal && !bCart && !bPlays) { return false; }
	if (bCart)
	{
		// A cart is drawn here once there is a horse that can walk to draw it; until then it stays a placed prop.
		const int32 HorseKind = Render.KindOf(TEXT("animal_horse_a"));
		const bool bHorse = (Animated(HorseKind) && Render.Kind(HorseKind).Has(EWbClip::Walk)) || (bStandIn && Animated(Render.KindOf(TEXT("animal_cow_a"))));
		const FWbAssetInfo* Info = FWbAssets::Get().Find(P.Asset);
		if (Kind < 0 || !bHorse || !Info) { return false; }
		const FWbWeatherInstance Weather = WbWeather::ForPlaced(*Info, P.Pos, 0.0f);
		FCart C;
		C.Body = Kind;
		C.BodySlot = Render.Add(Kind, P.Seed, &Weather);
		C.Park = C.Pos = FVector2D(P.Pos.X, P.Pos.Y);
		C.ParkYaw = C.Yaw = FMath::DegreesToRadians(double(P.Bearing));
		C.Z = GroundZ;
		if (const FVector* Hitch = Info->Anchors.Find(TEXT("hitch"))) { C.Hitch = *Hitch; } else { C.Hitch = FVector(0.0, Info->BoundsM.Min.Y, 0.0); }
		if (const FVector* Seat = Info->Anchors.Find(TEXT("seat"))) { C.Seat = *Seat; }
		for (const FWbAssetPart& Part : Info->Parts)
		{
			const int32 WheelKind = Part.Kind == TEXT("wheelset") ? Render.KindOf(Part.Mesh) : -1;
			if (WheelKind < 0) { continue; }
			double Radius = Part.At.Z;
			if (Part.Json.IsValid()) { Part.Json->TryGetNumberField(TEXT("radius"), Radius); }
			C.WheelKind.Add(WheelKind);
			C.WheelSlot.Add(Render.Add(WheelKind, P.Seed, &Weather));
			C.WheelAt.Add(Part.At);
			C.WheelRadius.Add(Radius);
		}
		Carts.Add(MoveTemp(C));
		return true;
	}
	if (bThing)
	{
		// Something a person moves about: drawn here so it can be moved, and only when somebody can walk.
		if (Kind < 0 || !Animated(Render.KindOf(TEXT("person_porter_a"))) && !bStandIn) { return false; }
	}
	else
	{
		if (!Animated(Kind) && Id.Contains(TEXT("_walk_")))
		{
			// The first pass's walking pose sets (person_walk_man_a_1) are retired: the animated figure walks.
			FString Base = Id.Replace(TEXT("_walk_"), TEXT("_"));
			int32 Under = INDEX_NONE;
			if (Base.FindLastChar(TEXT('_'), Under) && Base.Mid(Under + 1).IsNumeric()) { Base.LeftInline(Under); }
			Kind = Render.KindOf(FName(*Base));
		}
		if (!Animated(Kind) && bStandIn)
		{
			// Testing only: judge the behaviour before every figure has its clips.
			const TCHAR* Family = bPerson ? TEXT("person_man_a") : Id.Contains(TEXT("sheep")) ? TEXT("animal_sheep_a") : Id.Contains(TEXT("duck")) ? TEXT("animal_duck_a")
				: Id.Contains(TEXT("horse")) ? TEXT("animal_horse_a") : TEXT("animal_cow_a");
			Kind = Render.KindOf(Family);
			if (!Animated(Kind) && bAnimal && !Id.Contains(TEXT("duck"))) { Kind = Render.KindOf(TEXT("animal_cow_a")); }
		}
		if (!Animated(Kind))
		{
			Still.Add(FVector3d(P.Pos.X, P.Pos.Y, bPerson ? 0.45 : Id.Contains(TEXT("duck")) ? 0.0 : 1.1));
			return false;
		}
	}

	FAgent A;
	A.Kind = Kind;
	A.Placed = P.Asset;
	A.Cast = P.Asset;
	A.Seed = P.Seed * 2654435761u + uint32(Agents.Num()) * 40503u + 977u;
	A.Rng = A.Seed | 1u;
	A.Scale = P.Scale;
	A.bOnWater = P.bOnWater;
	A.bChild = Id.Contains(TEXT("child"));
	A.Home = FVector2D(P.Pos.X, P.Pos.Y);
	A.HomeYaw = FMath::DegreesToRadians(double(P.Bearing));
	A.Slot = Render.Add(Kind, A.Seed);
	A.Role = bThing ? ERole::Thing : ERole::Stand;
	A.Now.Pos = A.Home;
	A.Now.Z = GroundZ;
	A.Now.Yaw = A.HomeYaw;
	const FWbLifeKind& K = Render.Kind(Kind);
	if (K.bVat)
	{
		A.Now.Anim.Play(K.Resolve(EWbClip::Idle), 0.0);
		A.Now.Anim.Frame = Rand01(A.Rng) * K.Clips[A.Now.Anim.Clip].Frames;     // nobody in step with a neighbour
	}
	A.Was = A.Now;
	Agents.Add(MoveTemp(A));
	return true;
}

void AWbLife::Begin(const AWbTerrain* InTerrain, FWbSimBridge* InBridge, bool bInReview)
{
	Terrain = InTerrain;
	Bridge = InBridge;
	bReview = bInReview;
	bBegun = true;
	if (AGameModeBase* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode() : nullptr) { AddTickPrerequisiteActor(GameMode); }
	if (bOff || Agents.Num() == 0 || !Terrain)
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: life: nothing alive%s"), bOff ? TEXT(" (off: -nolife)") : TEXT(" (no figure has its clips yet)"));
		return;
	}
	const double T0 = FPlatformTime::Seconds();
	if (!bReview)
	{
		if (Bridge)
		{
			Rail = MakeUnique<FWbRailSim>();
			Bridge->AttachRail(*Rail);       // a reader: it never steps the world and never takes its events
			if (!Rail->IsAttached()) { Rail.Reset(); }
		}
		World.bThingsMove = false;
		World.Build(*Terrain, Rail.Get());
		GroundRevision = Terrain->GetGroundRevision();
		for (const FVector3d& S : Still) { if (S.Z > 0.0) { World.AddObstacle(FVector2D(S.X, S.Y), S.Z); } }
		World.MarkTight();
		MapSeed = 0x9E3779B9u ^ uint32(Terrain->GetLand().GetMap().Objects.Num() * 7919);
		for (FAgent& A : Agents)
		{
			if (A.Role != ERole::Thing && !A.bOnWater) { A.Now.Z = World.SurfaceZ(A.Home.X, A.Home.Y); A.Was = A.Now; }
		}
		Redress(true);       // the clothes of the year, before anybody is given a part (a recast dresses too)
		AssignRoles();
		BuildHerds();
		BuildWaterfowl();
		BuildStations();
		BuildCarts();
		BuildBirds();
		// The world does not begin when the game does: everybody has been about their day for a minute already
		// (with no train in sight: the platforms are as the map filled them).
		bTrainsKnown = false;
		const int32 Before = FMath::RoundToInt32(FWbTune::Get().F(TEXT("life.preroll_s"), 60.0f) / StepSeconds);
		for (int32 I = 0; I < Before; ++I) { Step(StepSeconds); }
		for (FAgent& A : Agents) { A.Was = A.Now; }
	}
	int32 Animated = 0, ByRole[16] = { 0 };
	for (int32 I = 0; I < Render.NumKinds(); ++I) { Animated += Render.Kind(I).bVat ? 1 : 0; }
	for (const FAgent& A : Agents) { ++ByRole[int32(A.Role)]; }
	if (Flocks.Num() > 0)
	{
		FString Where;
		for (const FFlock& F : Flocks) { Where += FString::Printf(TEXT(" %s(%.0f,%.0f)"), F.Left >= 0.0 ? TEXT("roost") : TEXT("flock"), F.Home.X, F.Home.Y); }
		UE_LOG(LogWb, Display, TEXT("LogWb: life: birds at:%s"), *Where);
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: life: %d alive from %d animated meshes%s: %d villagers, %d walkers, %d passengers, %d at work, %d standing, %d seated, %d in %d herds, %d tethered, %d ducks and hens, %d birds, %d carts; %.0f ms"),
		Agents.Num(), Animated, bReview ? TEXT(" (review: every clip in turn)") : TEXT(""), ByRole[int32(ERole::Villager)], ByRole[int32(ERole::Walker)], ByRole[int32(ERole::Passenger)],
		ByRole[int32(ERole::Worker)], ByRole[int32(ERole::Stand)], ByRole[int32(ERole::Seated)], ByRole[int32(ERole::Herd)], Herds.Num(), ByRole[int32(ERole::Tethered)],
		ByRole[int32(ERole::Duck)] + ByRole[int32(ERole::Hen)], ByRole[int32(ERole::Bird)], Carts.Num(), (FPlatformTime::Seconds() - T0) * 1000.0);
}

bool AWbLife::Recast(FAgent& A, const TCHAR* Asset)
{
	// the clothes of the year (WbLifeWardrobe.cpp): the figure that plays this part now; none when the part has gone with its era
	const FName Want = Dress(FName(Asset), A.Seed, A.bChild);
	if (Want.IsNone()) { return false; }
	int32 Kind = Render.KindOf(Want);
	if (Kind < 0 || !Render.Kind(Kind).bVat) { Kind = Render.KindOf(Asset); }
	if (Kind < 0 || !Render.Kind(Kind).bVat || Kind == A.Kind) { return false; }
	A.Cast = FName(Asset);
	Render.Release(A.Kind, A.Slot);    // its first figure is never drawn again, and its slot goes to whoever comes next
	A.Kind = Kind;
	A.Slot = Render.Add(Kind, A.Seed);
	const FWbLifeKind& K = Render.Kind(Kind);
	A.Now.Anim = FWbLifeAnim();
	A.Now.Anim.Play(K.Resolve(EWbClip::Idle), 0.0);
	A.Now.Anim.Frame = Rand01(A.Rng) * K.Clips[A.Now.Anim.Clip].Frames;
	A.Was = A.Now;
	return true;
}

// Who does what follows from where the map put them and what their figure can do.
void AWbLife::AssignRoles()
{
	const FWbMapData& Map = Terrain->GetLand().GetMap();
	TArray<FVector2D> Stalls, Teams, Smithies, Young;
	for (const FAgent& A : Agents) { if (A.bChild) { Young.Add(A.Home); } }
	for (const FWbMapObject& O : Map.Objects)
	{
		const FString Id = O.Asset.ToString();
		if (Id.StartsWith(TEXT("smithy"))) { Smithies.Add(O.Pos); }
		if (Id.Contains(TEXT("market_stall"))) { Stalls.Add(O.Pos); }
		else if (Id.Contains(TEXT("_cart")) || Id.Contains(TEXT("wagon")) || Id.Contains(TEXT("carriage")) || Id.Contains(TEXT("plough")) || Id.StartsWith(TEXT("animal_horse"))) { Teams.Add(O.Pos); }
	}
	const auto Near = [](const TArray<FVector2D>& List, const FVector2D& P, double R)
	{
		for (const FVector2D& Q : List) { if (FVector2D::DistSquared(P, Q) < R * R) { return true; } }
		return false;
	};
	// The map places men and women; what each is doing there says which figure he is: the man at the water is
	// the angler, the one at the smithy the smith, those in the fields the farm hands, those in the yard the
	// labourers, and some on the platform have their luggage with them.
	TSet<int32> SmithyTaken;
	for (FAgent& A : Agents)
	{
		const FString Id = A.Placed.ToString();
		// (Only the map's plain men and women: a map that already places the smith as the smith is left alone.)
		if (!Id.StartsWith(TEXT("person_man_")) && !Id.StartsWith(TEXT("person_woman_"))) { continue; }
		const uint8 Ground = Map.Ground[Map.TileIndex(FMath::Clamp(int32(A.Home.X / 8.0), 0, Map.W - 1), FMath::Clamp(int32(A.Home.Y / 8.0), 0, Map.H - 1))];
		const float Dice = Rand01(A.Rng);
		float SD = 99.0f, WZ = 0.0f;
		const bool bWaterside = World.Shore(A.Home.X, A.Home.Y, SD, WZ) && SD < 3.5f;
		int32 Smithy = -1;
		for (int32 S = 0; S < Smithies.Num(); ++S) { if (FVector2D::DistSquared(Smithies[S], A.Home) < 9.0 * 9.0 && !SmithyTaken.Contains(S)) { Smithy = S; } }
		if (Near(Stalls, A.Home, 2.4) || Near(Teams, A.Home, 3.0)) { continue; }
		if (World.Lift(A.Home.X, A.Home.Y) > 0.8) { if (Dice < 0.4f) { Recast(A, Id.Contains(TEXT("woman")) ? TEXT("person_traveller_b") : TEXT("person_traveller_a")); } }
		else if (bWaterside && !Near(Young, A.Home, 3.5)) { Recast(A, TEXT("person_angler_a")); }
		else if (Smithy >= 0) { if (Recast(A, TEXT("person_smith_a"))) { SmithyTaken.Add(Smithy); } }
		else if (Ground == uint8(EWbGround::Meadow)) { Recast(A, TEXT("person_mower_a")); }
		else if (Ground >= uint8(EWbGround::FieldCereal) && Ground <= uint8(EWbGround::FieldPloughed)) { Recast(A, TEXT("person_farmhand_a")); }
		else if (Ground == uint8(EWbGround::Gravel) && Dice < 0.6f) { Recast(A, TEXT("person_labourer_a")); }
	}
	for (int32 I = 0; I < Agents.Num(); ++I)
	{
		FAgent& A = Agents[I];
		const FWbLifeKind& K = Render.Kind(A.Kind);
		const FString Id = A.Placed.ToString();
		A.Timer = Range(A.Rng, 2.0, 40.0);
		A.Cruise = FMath::Max(double(K.NaturalSpeed(EWbClip::Walk)), 0.3) * Range(A.Rng, 0.90, 1.10);
		A.Side = float(Range(A.Rng, 0.25, 0.5));
		if (A.Role == ERole::Thing || (!Id.StartsWith(TEXT("person_")) && !Id.StartsWith(TEXT("animal_")))) { continue; }
		if (Id.StartsWith(TEXT("animal_")))
		{
			if (Id.Contains(TEXT("duck"))) { A.Role = ERole::Duck; }
			else if (Id.Contains(TEXT("hen")))
			{
				A.Role = ERole::Hen;
				A.Cruise = FMath::Max(double(K.NaturalSpeed(EWbClip::Walk)), 0.15);
				StopAt(A, Range(A.Rng, 1.0, 9.0), EWbClip::Peck);
			}
			// A bird the map places stands on the ground (rooks behind the plough, starlings among the cattle);
			// the ones that fly come with the land (BuildBirds). A dog sits or stands by its master.
			else if (Id.Contains(TEXT("rook")) || Id.Contains(TEXT("starling")) || Id.Contains(TEXT("bird"))) { A.Role = ERole::Tethered; A.StandClip = EWbClip::Perch; }
			else if (Id.Contains(TEXT("dog"))) { A.Role = ERole::Tethered; A.StandClip = (A.Seed & 1u) ? EWbClip::Sit : EWbClip::Idle; }
			else { A.Role = ERole::Herd; }     // BuildHerds tells the tethered from the free
			continue;
		}
		const bool bWalks = K.Has(EWbClip::Walk);
		const int32 Tile = Map.TileIndex(FMath::Clamp(int32(A.Home.X / 8.0), 0, Map.W - 1), FMath::Clamp(int32(A.Home.Y / 8.0), 0, Map.H - 1));
		const uint8 Ground = Map.Ground[Tile];
		const bool bVillage = Ground == uint8(EWbGround::RoadCobble) || Ground == uint8(EWbGround::Paving) || Ground == uint8(EWbGround::LaneDirt) || Ground == uint8(EWbGround::Garden) || Ground == uint8(EWbGround::Grass);
		const bool bLane = Ground == uint8(EWbGround::RoadCobble) || Ground == uint8(EWbGround::LaneDirt);
		float SD = 99.0f, WZ = 0.0f;
		const bool bWaterside = World.Shore(A.Home.X, A.Home.Y, SD, WZ) && SD < 3.5f;
		if (Id.Contains(TEXT("seated"))) { A.Role = ERole::Seated; A.StandClip = EWbClip::Sit; }
		else if (Id.Contains(TEXT("porter"))) { A.Role = ERole::Porter; }
		else if (Id.Contains(TEXT("guard"))) { A.Role = ERole::Guard; }
		else if (Id.Contains(TEXT("stationmaster"))) { A.Role = ERole::Stand; }
		else if (World.Lift(A.Home.X, A.Home.Y) > 0.8 && bWalks) { A.Role = ERole::Passenger; }
		// Those out for a walk: a plain figure the map stands on a street or a lane (only its place and its
		// facing say so), and the first pass's walking figures.
		else if (bWalks && (Id.Contains(TEXT("_walk_")) || (bLane && !A.bChild && (Id.StartsWith(TEXT("person_man_")) || Id.StartsWith(TEXT("person_woman_"))) && !Near(Stalls, A.Home, 2.4) && !Near(Teams, A.Home, 3.0)))) { A.Role = ERole::Walker; }
		else if (K.Has(EWbClip::Work) && !Near(Stalls, A.Home, 2.4)) { A.Role = ERole::Worker; }
		else if (Near(Stalls, A.Home, 2.4) || Near(Teams, A.Home, 3.0) || bWaterside || !bVillage || !bWalks || !World.Free(A.Home.X, A.Home.Y)) { A.Role = ERole::Stand; }
		else { A.Role = ERole::Villager; Villagers.Add(I); }
	}
	// Those who walk in twos.
	for (int32 I = 0; I < Agents.Num(); ++I)
	{
		FAgent& A = Agents[I];
		if (A.Role != ERole::Walker || A.Partner >= 0) { continue; }
		int32 Best = -1;
		double BestD = 3.0 * 3.0;
		for (int32 J = I + 1; J < Agents.Num(); ++J)
		{
			const FAgent& B = Agents[J];
			const double D = FVector2D::DistSquared(A.Home, B.Home);
			if (B.Role == ERole::Walker && B.Partner < 0 && D < BestD) { BestD = D; Best = J; }
		}
		if (Best >= 0) { A.Partner = Best; Agents[Best].Partner = I; Agents[Best].Stage = 9; }      // stage 9: walks beside its partner
	}
}

double WbLife::WrapPi(double A)
{
	A = FMath::Fmod(A + UE_DOUBLE_PI, UE_DOUBLE_TWO_PI);
	return (A < 0.0 ? A + UE_DOUBLE_TWO_PI : A) - UE_DOUBLE_PI;
}

void AWbLife::PlayClip(FAgent& A, EWbClip Clip, bool bRestart)
{
	const FWbLifeKind& K = Render.Kind(A.Kind);
	const int32 Index = K.Resolve(Clip);
	if (Index < 0) { return; }
	if (A.Now.Anim.Clip != Index)
	{
		const FWbLifeClip& C = K.Clips[Index];
		// A loop is joined anywhere (so no two start together); a clip that ends is played from its start.
		A.Now.Anim.Play(Index, (C.bLoop && !bRestart) ? double(Rand01(A.Rng)) * C.Frames : 0.0);
	}
	else if (bRestart) { A.Now.Anim.Frame = 0.0; }
}

void AWbLife::StopAt(FAgent& A, double Seconds, EWbClip Clip, bool bFace, double FaceYaw)
{
	A.Do = EDo::Stand;
	A.Timer = Seconds;
	A.StandClip = Clip;
	A.bFace = bFace;
	A.FaceYaw = FaceYaw;
	A.Path.Reset();
	A.PathAt = 0;
}

bool AWbLife::Stand(FAgent& A, double Dt)
{
	const FWbLifeKind& K = Render.Kind(A.Kind);
	// Come to rest first: the last steps are still walked.
	if (A.Speed > 0.05)
	{
		A.Speed = FMath::Max(A.Speed - 3.0 * Dt, 0.0);
		const double Move = A.Speed * Dt;
		A.Now.Pos += Heading(A.Now.Yaw) * Move;
		if (A.Now.Anim.Clip == K.Resolve(A.MoveClip)) { Stride(A, Move, Dt); return false; }
	}
	A.Speed = 0.0;
	if (A.bFace)
	{
		const double Turn = FMath::Clamp(WrapPi(A.FaceYaw - A.Now.Yaw), -2.4 * Dt, 2.4 * Dt);
		A.Now.Yaw = WrapPi(A.Now.Yaw + Turn);
	}
	PlayClip(A, A.StandClip);
	A.Now.Anim.Advance(Dt * K.Fps, Dt * K.Fps, Dt);
	A.Timer -= Dt;
	return A.Timer <= 0.0;
}

bool AWbLife::GoTo(FAgent& A, const FVector2D& To, bool bWide)
{
	// >>> rail (the decades): a route on a 4 km map costs about 2 ms to plan, and a whole county of people asked for
	// some 270 a second: the frame time's spikes. A frame plans a few (life.routes_per_frame), and nobody far from
	// the camera plans one at all (life.route_far_m): they keep their place a while and ask again, as when no way
	// is found.
	{
		const FWbTune& Tune = FWbTune::Get();
		if (bHaveEye && FVector2D::DistSquared(A.Now.Pos, EyeXY) > FMath::Square(double(Tune.F(TEXT("life.route_far_m"), 1200.0f)))) { return false; }
		if (RoutesThisFrame >= FMath::RoundToInt32(Tune.F(TEXT("life.routes_per_frame"), 3.0f))) { return false; }
		++RoutesThisFrame;
	}
	// <<< rail
	TArray<FWbLifePathPoint> Path;
	if (bWide)
	{
		// With a cart behind: whoever and whatever stands about is given a berth (a standing horse a wide one).
		TArray<FVector3d> Standing;
		for (const FAgent& B : Agents)
		{
			if (&B == &A || B.Now.bHidden || B.Speed > 0.05 || B.Role == ERole::Bird || B.Role == ERole::Duck || B.Role == ERole::Herd || B.Role == ERole::Rider || B.Role == ERole::Hen) { continue; }
			const bool bHorse = B.Role == ERole::Draught || B.Role == ERole::Tethered;
			if (FVector2D::DistSquared(B.Now.Pos, A.Now.Pos) > 4.0) { Standing.Add(FVector3d(B.Now.Pos.X, B.Now.Pos.Y, bHorse ? 2.2 : 1.3)); }
		}
		for (int32 C = 0; C < Carts.Num(); ++C) { if (C != A.Group) { Standing.Add(FVector3d(Carts[C].Pos.X, Carts[C].Pos.Y, 2.4)); } }
		World.TempBlock(Standing);
	}
	const bool bFound = World.FindPath(A.Now.Pos, To, Path, nullptr, bWide);
	if (bWide) { World.TempClear(); }
	if (!bFound || Path.Num() == 0) { return false; }
	A.Path = MoveTemp(Path);
	A.PathAt = A.Path.Num() > 1 ? 1 : 0;
	if (A.Path[0].Link >= 0) { A.PathAt = 0; }       // it stands on the foot of a link: take it
	A.Do = EDo::Walk;
	A.LinkAt = -1;
	return true;
}

void AWbLife::GoStraight(FAgent& A, const FVector2D& To)
{
	A.Path.Reset();
	FWbLifePathPoint P;
	P.P = To;
	A.Path.Add(P);
	A.PathAt = 0;
	A.Do = EDo::Walk;
	A.LinkAt = -1;
}

bool AWbLife::TrainNear(const FVector2D& P, double Radius) const
{
	for (const FTrainNow& T : Trains)
	{
		if (T.Speed < 0.3) { continue; }
		for (const FTrainNow::FVehicle& V : T.Vehicles)
		{
			if (FVector2D::DistSquared(FVector2D(V.Pos.X, V.Pos.Y), P) < FMath::Square(Radius + V.Length * 0.5)) { return true; }
		}
	}
	return false;
}

void AWbLife::Stride(FAgent& A, double Move, double Dt)
{
	const FWbLifeKind& K = Render.Kind(A.Kind);
	PlayClip(A, A.MoveClip);
	const FWbLifeClip* Clip = K.Clips.IsValidIndex(A.Now.Anim.Clip) ? &K.Clips[A.Now.Anim.Clip] : nullptr;
	const double Frames = (Clip && Clip->StrideM > 0.0f) ? Move / Clip->StrideM * Clip->Frames : Dt * K.Fps;
	A.Now.Anim.Advance(Frames, Dt * K.Fps, Dt);
}

// One step along the way. The feet never slide: the walk clip moves on by exactly the ground covered.
bool AWbLife::Walk(FAgent& A, double Dt)
{
	const FWbLifeKind& K = Render.Kind(A.Kind);
	if (A.LinkAt >= 0)
	{
		const FWbLifeLink& L = World.Links[A.LinkAt];
		const FVector2D End = A.bLinkReverse ? L.A : L.B;
		if (L.Points.Num() < 2)
		{
			// Through a building: out of sight for a while, then out of the other door.
			A.Now.bHidden = true;
			A.Timer -= Dt;
			if (A.Timer > 0.0) { return false; }
			A.Now.bHidden = false;
			A.Now.Pos = End;
			A.bJumped = true;
		}
		else
		{
			A.Speed = FMath::Min(A.Speed + 2.0 * Dt, A.Cruise * 0.8);       // stairs are taken a little slower
			const double Move = A.Speed * Dt;
			A.LinkDist += Move;
			double Left = A.bLinkReverse ? L.Length - A.LinkDist : A.LinkDist;
			Left = FMath::Clamp(Left, 0.0, L.Length);
			FVector P = L.Points[0];
			FVector Dir(0, 1, 0);
			for (int32 I = 1; I < L.Points.Num(); ++I)
			{
				const double Seg = FVector::Dist(L.Points[I - 1], L.Points[I]);
				if (Left <= Seg || I == L.Points.Num() - 1)
				{
					P = FMath::Lerp(L.Points[I - 1], L.Points[I], Seg > 1e-6 ? FMath::Clamp(Left / Seg, 0.0, 1.0) : 0.0);
					Dir = (L.Points[I] - L.Points[I - 1]) * (A.bLinkReverse ? -1.0 : 1.0);
					break;
				}
				Left -= Seg;
			}
			A.Now.Pos = FVector2D(P.X, P.Y);
			A.Now.Z = P.Z;
			if (FVector2D(Dir.X, Dir.Y).SizeSquared() > 1e-6)
			{
				const double Want = FMath::Atan2(Dir.X, Dir.Y);
				A.Now.Yaw = WrapPi(A.Now.Yaw + FMath::Clamp(WrapPi(Want - A.Now.Yaw), -4.0 * Dt, 4.0 * Dt));
			}
			Stride(A, Move, Dt);
			if (A.LinkDist < L.Length) { return false; }
			A.Now.Pos = End;
		}
		A.LinkAt = -1;
		A.Now.Z = World.SurfaceZ(A.Now.Pos.X, A.Now.Pos.Y);
		++A.PathAt;       // past the link's far end
		return A.PathAt >= A.Path.Num();
	}
	if (A.PathAt >= A.Path.Num()) { return true; }
	const bool bLast = A.PathAt == A.Path.Num() - 1;
	FVector2D To = A.Path[A.PathAt].P;
	if (!bLast && A.PathAt > 0 && A.Path[A.PathAt].Link < 0)
	{
		// Keep to the right of the line, so two who meet pass each other.
		const FVector2D Along = (To - A.Path[A.PathAt - 1].P).GetSafeNormal();
		const FVector2D Aside = To + FVector2D(Along.Y, -Along.X) * A.Side;
		if (World.Free(Aside.X, Aside.Y)) { To = Aside; }
	}
	const FVector2D Delta = To - A.Now.Pos;
	const double Dist = Delta.Size();
	if (Dist < FMath::Max(0.22, A.Speed * Dt * 1.6))
	{
		if (A.Path[A.PathAt].Link >= 0)
		{
			A.LinkAt = A.Path[A.PathAt].Link;
			A.bLinkReverse = A.Path[A.PathAt].bReverse;
			A.LinkDist = 0.0;
			A.Timer = World.Links[A.LinkAt].Seconds;
			++A.PathAt;       // the far end
			return false;
		}
		++A.PathAt;
		if (A.PathAt >= A.Path.Num()) { return true; }
		return false;
	}
	// The line is crossed when no train is coming; whoever is already on the rails walks on.
	const uint8 Here = World.Flags(A.Now.Pos.X, A.Now.Pos.Y);
	if ((Here & FWbLifeWorld::Rails) == 0)
	{
		const FVector2D Ahead = A.Now.Pos + Delta / Dist * FMath::Min(Dist, 3.0);
		// (Only where the rails are crossed: a platform's edge is beside them, not across them.)
		if ((World.Flags(Ahead.X, Ahead.Y) & FWbLifeWorld::Crossing) && bTrainsKnown && TrainNear(Ahead, 45.0))
		{
			A.Speed = FMath::Max(A.Speed - 3.0 * Dt, 0.0);
			if (A.Speed <= 0.0)
			{
				PlayClip(A, EWbClip::Idle);
				A.Now.Anim.Advance(Dt * K.Fps, Dt * K.Fps, Dt);
				return false;
			}
		}
	}
	// Whoever is in the way. A walker steps round another walker and waits for a horse or a cart that moves;
	// a horse with a cart waits for whoever is before it (and finds another way if they stay).
	const bool bCart = A.Role == ERole::Draught;
	const FVector2D Fwd = Delta / Dist, Right(Fwd.Y, -Fwd.X);
	const double Mine = bCart ? 1.0 : 0.3;
	double Slow = 1.0, Step = 0.0;
	const auto Meet = [&](const FVector2D& P, double R, bool bMoves)
	{
		const FVector2D D = P - A.Now.Pos;
		const double Ahead = FVector2D::DotProduct(D, Fwd), Aside = FVector2D::DotProduct(D, Right);
		const double Look = (bCart || R > 0.6) ? 3.2 + R : 1.5;
		if (Ahead < -0.1 || Ahead > Look || FMath::Abs(Aside) > Mine + R + 0.25) { return; }
		if (bCart || (R > 0.6 && bMoves)) { Slow = 0.0; }
		else
		{
			Step += (Aside >= 0.0 ? -1.0 : 1.0) * (R > 0.6 ? 1.6 : 0.8);
			if (Ahead < 0.55 && R <= 0.6) { Slow = FMath::Min(Slow, 0.35); }
		}
	};
	for (const FAgent& B : Agents)
	{
		if (&B == &A || B.Now.bHidden || B.Role == ERole::Bird || B.Role == ERole::Duck || B.Role == ERole::Herd || B.Role == ERole::Rider || B.Role == ERole::Hen || B.Role == ERole::Thing) { continue; }
		if (FMath::Abs(B.Now.Pos.X - A.Now.Pos.X) > 6.0 || FMath::Abs(B.Now.Pos.Y - A.Now.Pos.Y) > 6.0) { continue; }
		if ((A.Partner >= 0 && &Agents[A.Partner] == &B) || (B.Partner >= 0 && &Agents[B.Partner] == &A)) { continue; }
		const bool bHorse = B.Role == ERole::Draught || (B.Role == ERole::Tethered && B.Placed.ToString().Contains(TEXT("horse")));
		Meet(B.Now.Pos, bHorse ? 0.9 : 0.3, B.Speed > 0.05);
		// Nobody stops on a spot that is taken: a step short of it will do.
		if (bLast && !bCart && B.Speed < 0.05 && Dist < 1.0 && FVector2D::DistSquared(B.Now.Pos, To) < 0.45 * 0.45) { return true; }
	}
	for (int32 C = 0; C < Carts.Num(); ++C)
	{
		if (bCart && C == A.Group) { continue; }
		const bool bMoves = Agents.IsValidIndex(Carts[C].Horse) && Agents[Carts[C].Horse].Speed > 0.05;
		Meet(Carts[C].Pos, 1.4, bMoves);
	}
	FVector2D Aim = Delta;
	if (Step != 0.0 && Slow > 0.0)
	{
		const FVector2D Round = A.Now.Pos + Fwd * 1.2 + Right * FMath::Clamp(Step, -1.6, 1.6);
		if (World.Free(Round.X, Round.Y)) { Aim = Round - A.Now.Pos; }
	}
	A.Held = Slow <= 0.0 ? A.Held + Dt : 0.0;
	const double Want = FMath::Atan2(Aim.X, Aim.Y);
	const double Err = WrapPi(Want - A.Now.Yaw);
	const double TurnRate = bCart ? 0.9 : A.bChild ? 4.5 : 3.6;
	A.Now.Yaw = WrapPi(A.Now.Yaw + FMath::Clamp(Err, -TurnRate * Dt, TurnRate * Dt));
	double Wish = A.Cruise * (FMath::Abs(Err) > 1.2 ? 0.25 : FMath::Abs(Err) > 0.6 ? 0.7 : 1.0);
	if (bLast) { Wish = FMath::Min(Wish, FMath::Max(0.35, Dist * 1.6)); }       // ease into the last step
	Wish *= Slow;
	A.Speed = FMath::Max(A.Speed + FMath::Clamp(Wish - A.Speed, -3.0 * Dt, 1.8 * Dt), 0.0);
	if (Slow <= 0.0 && A.Speed < 0.05)
	{
		// Waiting: on its feet, not frozen in mid stride.
		A.Speed = 0.0;
		PlayClip(A, EWbClip::Idle);
		A.Now.Anim.Advance(Dt * K.Fps, Dt * K.Fps, Dt);
		return false;
	}
	const double Move = FMath::Min(A.Speed * Dt, Dist);
	A.Now.Pos += Heading(A.Now.Yaw) * Move;
	A.Now.Z = World.SurfaceZ(A.Now.Pos.X, A.Now.Pos.Y);
	Stride(A, Move, Dt);
	return false;
}

// The gallery: each figure plays every clip it has in turn, and walks its locomotion clips up and down a
// line, moved by exactly the clip's stride per loop. A foot that slides here slides in the game.
void AWbLife::StepReview(FAgent& A, double Dt)
{
	const FWbLifeKind& K = Render.Kind(A.Kind);
	if (K.Clips.Num() == 0) { return; }
	A.ReviewLeft -= Dt;
	if (A.ReviewLeft <= 0.0)
	{
		A.ReviewClip = (A.ReviewClip + 1) % K.Clips.Num();
		const FWbLifeClip& Next = K.Clips[A.ReviewClip];
		A.ReviewLeft = FMath::Max(6.0, 2.0 * Next.Seconds(K.Fps));
		A.Now.Anim.Play(A.ReviewClip, Next.bLoop ? -1.0 : 0.0);
		if (!Next.bLoop) { A.Now.Anim.Frame = 0.0; }
	}
	const FWbLifeClip& Clip = K.Clips[A.Now.Anim.Clip];
	double Frames = Dt * K.Fps;
	if (Clip.StrideM > 0.0f)
	{
		const double Pace = Clip.StrideM / Clip.Seconds(K.Fps);
		// Up and down a line through home: turn round when 5 m out.
		const double Along = FVector2D::DotProduct(A.Now.Pos - A.Home, Heading(A.HomeYaw));
		if (Along > 5.0) { A.Stage = 1; } else if (Along < -5.0) { A.Stage = 0; }
		const double Want = A.HomeYaw + (A.Stage == 1 ? UE_DOUBLE_PI : 0.0);
		A.Now.Yaw = WrapPi(A.Now.Yaw + FMath::Clamp(WrapPi(Want - A.Now.Yaw), -2.2 * Dt, 2.2 * Dt));
		const double Move = Pace * Dt;
		A.Now.Pos += Heading(A.Now.Yaw) * Move;
		Frames = Move / Clip.StrideM * Clip.Frames;
		A.Now.Z = Terrain ? Terrain->HeightAt(A.Now.Pos.X, A.Now.Pos.Y) : A.Now.Z;
	}
	A.Now.Anim.Advance(Frames, Dt * K.Fps, Dt);
}

void AWbLife::ReadTrains()
{
	Trains.Reset();
	if (!Bridge) { return; }
	static TArray<FWbTrainPose> Poses;
	Bridge->GetTrains(Poses);
	FWbAssets& Assets = FWbAssets::Get();
	for (const FWbTrainPose& P : Poses)
	{
		FTrainNow& T = Trains.AddDefaulted_GetRef();
		T.Id = P.Id;
		T.State = P.State;
		T.Speed = FMath::Abs(P.SpeedMS);
		for (const FWbVehiclePose& V : P.Vehicles)
		{
			if (!V.bVisible) { continue; }   // rail (building): still inside the depot
			FTrainNow::FVehicle& Out = T.Vehicles.AddDefaulted_GetRef();
			Out.Pos = V.Body.Pos;
			Out.Fwd = V.Body.Forward;
			Out.Asset = V.Asset;
			Out.bCoach = V.Asset.ToString().StartsWith(TEXT("coach"));
			if (const FWbAssetInfo* Info = Assets.Find(V.Asset); Info && Info->BoundsM.IsValid) { Out.Length = Info->BoundsM.GetSize().Y; }
		}
	}
}

void AWbLife::Step(double Dt)
{
	if (!bReview)
	{
		StepStations(Dt);
		StepHerds(Dt);
	}
	int32 Walking = 0, Hidden = 0;
	// big maps and memory: somebody far from the camera (life.step_far_m) is stepped one step in eight, eight steps' worth at
	// once: nobody can see them move from there, and a big map has tens of thousands of them.
	const double StepFar = FWbTune::Get().F(TEXT("life.step_far_m"), 1500.0f);
	const bool bThrottle = bHaveEye && !bReview && StepFar > 0.0;
	for (int32 I = 0; I < Agents.Num(); ++I)
	{
		FAgent& A = Agents[I];
		A.Was = A.Now;
		A.bJumped = false;
		if (bReview) { StepReview(A, Dt); continue; }
		double D = Dt;
		if (bThrottle && FVector2D::DistSquared(A.Now.Pos, EyeXY) > StepFar * StepFar && A.Role != ERole::Draught && A.Role != ERole::Rider)
		{
			if (((int64(I) + StepsDone) & 7) != 0) { continue; }
			D = Dt * 8.0;
		}
		switch (A.Role)
		{
		case ERole::Villager: StepVillager(A, I, D); break;
		case ERole::Walker: StepWalker(A, I, D); break;
		case ERole::Worker: StepWorker(A, D); break;
		case ERole::Passenger: StepPassenger(A, I, D); break;
		case ERole::Porter: StepPorter(A, I, D); break;
		case ERole::Guard: StepGuard(A, I, D); break;
		case ERole::Herd: if (Herds.IsValidIndex(A.Group)) { StepHerdAnimal(A, I, Herds[A.Group], D); } break;
		case ERole::Duck: StepDuck(A, I, D); break;
		case ERole::Bird: StepBird(A, I, D); break;
		case ERole::Hen: StepHen(A, D); break;
		case ERole::Draught: case ERole::Thing: case ERole::Rider: break;      // moved by their cart, their porter
		default: StepIdler(A, I, D); break;
		}
		if (A.bJumped) { A.Was = A.Now; }
		Walking += A.Speed > 0.1 ? 1 : 0;
		Hidden += A.Now.bHidden ? 1 : 0;
	}
	if (!bReview)
	{
		for (int32 C = 0; C < Carts.Num(); ++C)
		{
			if (Agents.IsValidIndex(Carts[C].Horse)) { StepCart(Agents[Carts[C].Horse], C, Dt); }
		}
	}
	Stats.Walking = Walking;
	Stats.Hidden = Hidden;
}

void AWbLife::Draw(double Alpha, bool bCut)
{
	// How big a metre is on screen at one metre: a figure fewer pixels tall than life.min_px is drawn at rest.
	const FWbTune& Tune = FWbTune::Get();
	const double MinPx = Tune.F(TEXT("life.min_px"), 3.0f);
	Render.SetShadows(Tune.F(TEXT("life.shadows"), 1.0f) > 0.5f);
	FVector Eye = FVector::ZeroVector;
	double PxAtOne = 0.0;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager && GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
	{
		Eye = Wb::ToMap(PC->PlayerCameraManager->GetCameraLocation());
		const double HalfFov = FMath::DegreesToRadians(FMath::Clamp(double(PC->PlayerCameraManager->GetFOVAngle()), 1.0, 170.0)) * 0.5;
		PxAtOne = 0.5 * GEngine->GameViewport->Viewport->GetSizeXY().X / FMath::Tan(HalfFov);
	}
	int32 Far = 0;
	for (const FAgent& A : Agents)
	{
		if (A.Now.bHidden) { Render.Hide(A.Kind, A.Slot); continue; }
		const FVector2D Pos = FMath::Lerp(A.Was.Pos, A.Now.Pos, Alpha);
		const double Z = FMath::Lerp(A.Was.Z, A.Now.Z, Alpha);
		const double Yaw = LerpAngle(A.Was.Yaw, A.Now.Yaw, Alpha);
		FRotator Rot(0.0, FWbAssets::YawForBearing(FMath::RadiansToDegrees(Yaw)), 0.0);
		if (A.Role == ERole::Bird || A.Role == ERole::Thing)
		{
			// The asset's front is Unreal +Y: nose up is a turn about its X, a bank about its Y.
			Rot.Roll = FMath::RadiansToDegrees(FMath::Lerp(A.Was.Pitch, A.Now.Pitch, float(Alpha)));
			Rot.Pitch = FMath::RadiansToDegrees(FMath::Lerp(A.Was.Roll, A.Now.Roll, float(Alpha)));
		}
		const FTransform Xf(Rot, Wb::ToUE(Pos.X, Pos.Y, Z), FVector(A.Scale));
		if (!Render.Kind(A.Kind).bVat) { Render.SetTransform(A.Kind, A.Slot, Xf); continue; }
		if (PxAtOne > 0.0)
		{
			const double Tall = FMath::Max(Render.Kind(A.Kind).BoundsM.GetSize().GetMax(), 0.3) * A.Scale;
			if (Tall * PxAtOne < MinPx * FVector::Dist(Eye, FVector(Pos.X, Pos.Y, Z))) { Render.SetFar(A.Kind, A.Slot, Xf); ++Far; continue; }
		}
		FWbLifeAnim Anim = A.Now.Anim;
		if (A.Was.Anim.Clip == Anim.Clip && A.Was.Anim.From == Anim.From)
		{
			Anim.Frame = FMath::Lerp(A.Was.Anim.Frame, Anim.Frame, Alpha);
			Anim.FromFrame = FMath::Lerp(A.Was.Anim.FromFrame, Anim.FromFrame, Alpha);
			Anim.Blend = FMath::Lerp(A.Was.Anim.Blend, Anim.Blend, float(Alpha));
		}
		Render.Set(A.Kind, A.Slot, Xf, Anim);
	}
	// Carts: the body where its horse has drawn it, the wheels turned by the road covered.
	for (const FCart& C : Carts)
	{
		if (C.Body < 0) { continue; }
		const FTransform Body(FRotator(0.0, FWbAssets::YawForBearing(FMath::RadiansToDegrees(C.Yaw)), 0.0), Wb::ToUE(C.Pos.X, C.Pos.Y, C.Z));
		Render.SetTransform(C.Body, C.BodySlot, Body);
		for (int32 W = 0; W < C.WheelKind.Num(); ++W)
		{
			// A wheelset spins about its X axis; running toward the front (-Y) the top goes forward.
			const FQuat Spin(FVector(1, 0, 0), C.Rolled / FMath::Max(C.WheelRadius[W], 0.1));
			Render.SetTransform(C.WheelKind[W], C.WheelSlot[W], FTransform(Spin, FWbAssets::AssetToUE(C.WheelAt[W])) * Body);
		}
	}
	Stats.Far = Far;
	Render.Push(bCut);
}

void AWbLife::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(Life);
	if (!bBegun || bOff || Agents.Num() == 0) { return; }
	// big maps and memory: the walking grid covers the ground's window round the camera; when that moves, so does the grid.
	// It is built on a worker thread from the people's kept lists, with the terrain's ground pinned meanwhile, and swapped in
	// when done (the grid's rebuild was 50 to 65 ms on the game thread on the 32 km region).
	if (NextWorld.IsValid() && bNextWorldDone.load())
	{
		const double W0 = FPlatformTime::Seconds();
		for (const FVector3d& S : Still) { if (S.Z > 0.0) { NextWorld->AddObstacle(FVector2D(S.X, S.Y), S.Z); } }
		NextWorld->MarkTight();
		World = MoveTemp(*NextWorld);
		NextWorld.Reset();
		if (Terrain) { Terrain->UnpinGround(); }
		UE_LOG(LogWb, Display, TEXT("LogWb: life: the walking grid followed the ground to (%d, %d), %dx%d m, built off the game thread in %.0f ms, %.1f ms here"),
			World.OX, World.OY, World.NX, World.NY, NextWorldMs, (FPlatformTime::Seconds() - W0) * 1000.0);
	}
	if (!bReview && Terrain && World.IsValid() && !NextWorld.IsValid() && Terrain->GetGroundRevision() != GroundRevision)
	{
		GroundRevision = Terrain->GetGroundRevision();
		TSharedPtr<FWbLifeWorld, ESPMode::ThreadSafe> Next = MakeShared<FWbLifeWorld, ESPMode::ThreadSafe>();
		Next->bThingsMove = World.bThingsMove;
		Next->Links = World.Links; Next->Doors = World.Doors; Next->Platforms = World.Platforms;
		NextWorld = Next;
		bNextWorldDone.store(false);
		Terrain->PinGround();
		const AWbTerrain* T = Terrain;
		std::shared_ptr<const wb::Snapshot> Snap = Rail ? Rail->Snapshot() : nullptr;
		Async(EAsyncExecution::ThreadPool, [this, Next, T, Snap]()
		{
			const double W0 = FPlatformTime::Seconds();
			Next->BuildFrom(*T, Snap, true);
			NextWorldMs = (FPlatformTime::Seconds() - W0) * 1000.0;
			bNextWorldDone.store(true);
		});
	}
	// The game's clock where there is one (it pauses, speeds up and is warped with the game); the frame's otherwise.
	const double Before = Clock;
	Clock = Bridge ? Bridge->GetSimSeconds() : Clock + double(DeltaTime);
	// rail (the decades): this frame's route budget, and where the camera is
	RoutesThisFrame = 0;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
	{
		const FVector Eye = Wb::ToMap(PC->PlayerCameraManager->GetCameraLocation());
		EyeXY = FVector2D(Eye.X, Eye.Y);
		bHaveEye = true;
	}
	if (!bReview) { StepWardrobe(double(DeltaTime)); }   // once a second: has the era turned? who can change out of sight?
	const int64 Target = FMath::FloorToInt64(Clock / StepSeconds);
	int64 Due = Target - StepsDone;
	// A hard cut (the film runs the world forward): live through the last stretch of what nobody saw, with
	// the trains unknown, so that everybody is somewhere sensible and nobody boards a train that was not there.
	const bool bCut = Due > 90 || Clock < Before;
	const int64 MaxCatchUp = FMath::RoundToInt64(FWbTune::Get().F(TEXT("life.catchup_s"), 40.0f) / StepSeconds);
	if (Due > MaxCatchUp) { StepsDone = Target - MaxCatchUp; Due = MaxCatchUp; }
	if (Due < 0) { StepsDone = Target; Due = 0; }
	const double T0 = FPlatformTime::Seconds();
	if (Due > 0) { ReadTrains(); }
	for (int64 I = 0; I < Due; ++I)
	{
		bTrainsKnown = !bCut || I >= Due - 3;
		Step(StepSeconds);
	}
	StepsDone = Target;
	const double T1 = FPlatformTime::Seconds();
	Draw(FMath::Clamp(Clock / StepSeconds - double(Target), 0.0, 1.0), bCut);
	const double T2 = FPlatformTime::Seconds();

	Stats.Agents = Agents.Num();
	Stats.Steps = int32(Due);
	Stats.StepMs = (T1 - T0) * 1000.0;
	Stats.PushMs = Render.GetStats().PushMs;
	Stats.DrawMs = (T2 - T1) * 1000.0 - Stats.PushMs;
	SumStep += Stats.StepMs; SumDraw += Stats.DrawMs; SumPush += Stats.PushMs;
	++LogFrames;
	LogClock += DeltaTime;
	if (LogClock >= 5.0)
	{
		// Where to point a camera: a cart on the road, somebody on the footbridge.
		FString Where;
		for (const FCart& C : Carts) { if (Agents.IsValidIndex(C.Horse) && Agents[C.Horse].Speed > 0.3) { Where += FString::Printf(TEXT(" cart(%.0f,%.0f)"), C.Pos.X, C.Pos.Y); } }
		for (const FAgent& A : Agents) { if (A.LinkAt >= 0 && !A.Now.bHidden) { Where += FString::Printf(TEXT(" bridge(%.0f,%.0f)"), A.Now.Pos.X, A.Now.Pos.Y); } }
		for (const FFlock& F : Flocks) { if (F.Left > 0.0) { Where += FString::Printf(TEXT(" roost-up(%.0f,%.0f)"), F.Tree.X, F.Tree.Y); } }
		UE_LOG(LogWb, Display, TEXT("LogWb: life: t=%.1f s  %d alive (%d walking, %d out of sight, %d too far to see move) in %d meshes; per frame: step %.3f ms, pose %.3f ms, push %.3f ms; %d routes, %.2f ms each;%s"),
			Clock, Agents.Num(), Stats.Walking, Stats.Hidden, Stats.Far, Render.GetStats().Kinds, SumStep / LogFrames, SumDraw / LogFrames, SumPush / LogFrames,
			World.Searches, World.Searches ? World.SearchMs / World.Searches : 0.0, *Where.Left(160));
		LogClock = 0.0; SumStep = SumDraw = SumPush = 0.0; LogFrames = 0;
	}
}

void AWbLife::EndPlay(const EEndPlayReason::Type Reason)
{
	// big maps and memory: a walking grid still being built off the thread reads the terrain and writes here; wait for it.
	if (NextWorld.IsValid())
	{
		while (!bNextWorldDone.load()) { FPlatformProcess::Sleep(0.0f); }
		NextWorld.Reset();
		if (Terrain) { Terrain->UnpinGround(); }
	}
	Super::EndPlay(Reason);
}
