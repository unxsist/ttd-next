// Ambient life: the people, animals and birds of the map, alive.
#pragma once

#include "CoreMinimal.h"
#include <atomic>
#include "GameFramework/Actor.h"
#include "WbLifeRender.h"
#include "WbLifeWorld.h"
#include "WbLife.generated.h"

struct FWbPlacement;
class AWbTerrain;
class FWbSimBridge;
class FWbRailSim;

/**
 * Presentation only. The simulation knows nothing of it and it never touches game state: it reads the
 * map (who was placed where, the ground, the roads, the fences, the water, the track, the platforms)
 * and the trains of the frame, and from those alone gives everybody something to do.
 *
 *   People     stand and talk where the map put them, go on errands to the doors of the village and
 *              come back, call on one another, stroll the lanes in twos, work where their figure has
 *              a work clip, sit where they sit.
 *   Platforms  the crowd waits and paces; when a train stands at the platform they walk to the coach
 *              doors and board, others get down and walk out into the village, the porter wheels his
 *              trolley along the train, the guard shows his flag before it starts; between trains
 *              the platform fills again from the village (over the footbridge where that is the way).
 *   Herds      graze, step, look up, lie down, each animal on its own timing, and drift across their
 *              field over minutes; a field is its parcel less water, track, buildings and fences.
 *   Carts      are drawn along the roads by a walking horse between the places the map parks them.
 *   Ducks      paddle and dabble on their water; birds wheel over the fields and lift from the trees
 *              when a train passes; hens scratch about the farm doors (they come with the farm: the map
 *              places none).
 *
 * Time is the game's: the life runs in steps of one simulation tick (1/30 s of game time) counted off
 * the bridge's clock, so it pauses and speeds up with the game, and what anybody does follows from the
 * map's seed, that clock and the trains: a film shot repeats. Between steps the picture is
 * interpolated, like the trains.
 *
 * How it comes to own a figure: AWbObjects::Build offers every placement to Claim() before drawing it.
 * A person, animal or bird whose asset carries vertex animation (a "vat" block in its sidecar) is taken
 * and drawn here; one without stays a plain placed mesh, standing where the map put it. Nobody walks
 * without a walk clip: a figure moves only as far as its clips allow.
 *
 * Command line: -nolife (everything stays placed and still), -lifestandin (testing: a figure without
 * clips is drawn with an animated one of its family, so behaviour can be judged before the art is in).
 * Tuning: life.* keys (FWbTune).
 */
UCLASS()
class WAYBILL_API AWbLife : public AActor
{
	GENERATED_BODY()

public:
	AWbLife();
	virtual ~AWbLife() override;
	static AWbLife* Get(const UObject* WorldContext);

	/** True when the life system draws this placement from now on (the caller must not). GroundZ: metres. */
	bool Claim(const FWbPlacement& Placement, double GroundZ);
	/** Everything is placed, the railway is built: work out who does what. Review: the asset gallery (every clip in turn). */
	void Begin(const AWbTerrain* Terrain, FWbSimBridge* Bridge, bool bReview);
	/**
	 * rail (building): the track changed while the game runs. When platforms were built or taken up, the walkable
	 * world is worked out again, every station keeps its platform, and each new platform gets a few people to
	 * wait on it (tune life.new_platform_crowd, 4, and two more who come off the first train): they board and
	 * alight as the crowds the map placed do.
	 */
	void OnRailwayChanged();

	virtual void Tick(float DeltaTime) override;

	struct FStats { int32 Agents = 0, Walking = 0, Hidden = 0, Far = 0; double StepMs = 0.0, DrawMs = 0.0, PushMs = 0.0; int32 Steps = 0; };
	const FStats& GetStats() const { return Stats; }

	// >>> sound: who and what near a point makes a sound, for the ear (defined in Audio/WbAudioLife.cpp; reads only)
	void GetSoundSources(const FVector2D& Around, double Radius, TArray<struct FWbLifeSound>& Out) const;
	// <<< sound
	// >>> roads-engine: people and animals on foot near a point (x, y, and their velocity), so the traffic stops for
	// those on the carriageway (defined in WbTraffic.cpp; reads only)
	void GetWalkers(const FVector2D& Around, double Radius, TArray<FVector4d>& Out) const;
	// <<< roads-engine

private:
	enum class ERole : uint8 { Stand, Seated, Villager, Walker, Worker, Passenger, Porter, Guard, Herd, Tethered, Duck, Bird, Draught, Thing, Rider, Hen };
	enum class EDo : uint8 { Stand, Walk, Inside };

	/** Where and how something is, at one step. */
	struct FState
	{
		FVector2D Pos = FVector2D::ZeroVector;   // map metres
		double Z = 0.0;                          // metres, what it stands on (or flies at)
		double Yaw = 0.0;                        // radians, compass: 0 = facing north, clockwise
		float Pitch = 0.0f, Roll = 0.0f;         // radians (birds)
		FWbLifeAnim Anim;
		bool bHidden = false;
	};

	struct FAgent
	{
		int32 Kind = -1, Slot = -1;
		FName Placed;                            // the id the map placed (its role may be read off it)
		FName Cast;                              // the figure it plays (the placed id, or what Recast made it), before the era dresses it
		bool bRedress = false;                   // its era's clothes differ from what it wears: it changes when out of sight
		uint32 Seed = 0, Rng = 1;
		float Scale = 1.0f;
		bool bOnWater = false;
		bool bChild = false;
		bool bJumped = false;                    // moved without walking this step: no blending from the old place
		ERole Role = ERole::Stand;
		FVector2D Home = FVector2D::ZeroVector;
		double HomeYaw = 0.0;
		int32 Group = -1;                        // herd, flock, platform, cart
		FState Now, Was;

		// what it is doing
		EDo Do = EDo::Stand;
		EWbClip StandClip = EWbClip::Idle;
		double Timer = 0.0;                      // seconds left of what it is doing
		double Speed = 0.0, Cruise = 1.2;        // metres a second: now, and its own pace
		double FaceYaw = 0.0;
		bool bFace = false;
		TArray<FWbLifePathPoint> Path;
		int32 PathAt = 0;
		int32 LinkAt = -1;                       // on a link: which, how far, which way
		double LinkDist = 0.0;
		bool bLinkReverse = false;
		float Side = 0.35f;                      // keeps this far to the right of its line
		uint8 Stage = 0;                         // where it is in its role's round
		int32 Target = -1;                       // a door, another job, a platform place
		int32 Partner = -1;                      // who it walks or talks with; a cart's horse
		int32 Visitor = -1;                      // who has come to talk
		FVector2D Goal = FVector2D::ZeroVector;
		double TalkLeft = 0.0;
		EWbClip MoveClip = EWbClip::Walk;        // what its legs do while it moves (a porter pushes)
		int32 Serial = -1, Door = -1;            // a passenger: the arrival it boarded at, the coach door it uses
		double Patience = 0.0;                   // seconds it will go on trying to get where it is going
		double Held = 0.0;                       // seconds it has been waiting for somebody in its way
		// review (the gallery)
		int32 ReviewClip = 0;
		double ReviewLeft = 0.0;
	};

	struct FHerd
	{
		TArray<int32> Members;
		uint8 Species = 0;                       // 0 cattle, 1 sheep, 2 horses
		FVector2D Centre = FVector2D::ZeroVector, Drift = FVector2D::ZeroVector;
		double DriftLeft = 0.0;
		uint32 Rng = 1;
		// the field: a window of the world's grid
		int32 X0 = 0, Y0 = 0, W = 0, H = 0;
		TBitArray<> Field;
		TArray<FIntPoint> Cells;                 // every cell of the field (to draw a place from)
		bool In(double X, double Y) const
		{
			const int32 Cx = FMath::FloorToInt32(X) - X0, Cy = FMath::FloorToInt32(Y) - Y0;
			return Cx >= 0 && Cy >= 0 && Cx < W && Cy < H && Field[Cy * W + Cx];
		}
	};

	/** A train as the life sees it this frame. */
	struct FTrainNow
	{
		uint32 Id = 0;
		uint8 State = 0;
		double Speed = 0.0;
		struct FVehicle { FVector Pos; FVector Fwd; FName Asset; double Length = 12.0; bool bCoach = false; };
		TArray<FVehicle> Vehicles;
	};
	struct FStation
	{
		int32 Platform = -1;                     // index into World.Platforms
		TArray<int32> Crowd;                     // passengers who wait here
		TArray<FVector2D> Places;                // where they wait
		TArray<int32> PlaceOf;                   // who has each place, -1 free
		int32 Porter = -1, Trolley = -1, Guard = -1;
		int32 Arrivals = 0;                      // trains that have stopped here
		int32 Boarded = 0, Alighted = 0, Meant = 0;   // at this stop: who got on, who got off, who meant to get on
		uint32 Train = 0;                        // the train standing here: its id + 1, or 0 for none
		double Stood = 0.0;                      // how long it has stood
		double LeavesIn = -1.0;                  // seconds until it starts, when the line says; -1 unknown
		TArray<FVector2D> DoorsOnPlatform;       // this stop: where to stand to board
		TArray<FVector2D> DoorsInTrain;          // and where the coach's doorway is
		TArray<int32> DoorTakers, DoorBusy;      // per door: how many have chosen it, who is on its step (-1 nobody)
		FVector2D Van = FVector2D::ZeroVector;   // abreast of the last vehicle (luggage)
		bool bGoing = false;
		double TopUp = 0.0;                      // rail (building): seconds until its crowd is next held against the waiting count
	};

	// ---- WbLife.cpp: the clock, the roles, moving and standing ----
	void Step(double Dt);
	void Draw(double Alpha, bool bCut);
	void AssignRoles();
	bool Recast(FAgent& A, const TCHAR* Asset);      // the same person, drawn as another figure (the smith at the smithy)

	// ---- WbLifeWardrobe.cpp: the clothes of the year ----
	/** The figure that plays Cast in this year's clothes (person_<year>_<pool>_<letter>); Cast itself in its own era or when no era set is
	 *  imported; NAME_None when the figure has no place in this year (a smith at his anvil in 2040). Seed: the person's own, so it is stable. */
	FName Dress(FName Cast, uint32 Seed, bool bChild) const;
	/** The game's year (or the tune's decade.year), and 1905 before the railway is read. */
	int32 WardrobeYear() const;
	/** Everybody into the clothes of WardrobeYear(): at once (bNow: before the first frame), or as each goes out of sight. */
	void Redress(bool bNow);
	void StepWardrobe(double RealDt);
	bool Wear(FAgent& A, FName Asset);               // the same person in another figure, its slot given back; false when there is none
	void StepReview(FAgent& A, double Dt);
	bool Walk(FAgent& A, double Dt);                 // true when it has arrived
	bool Stand(FAgent& A, double Dt);                // true when its time is up
	bool GoTo(FAgent& A, const FVector2D& To, bool bWide = false);   // plans the way; false when there is none (bWide: with a cart behind)
	void GoStraight(FAgent& A, const FVector2D& To); // a few steps, no planning (onto a threshold, to a coach door)
	void StopAt(FAgent& A, double Seconds, EWbClip Clip, bool bFace = false, double FaceYaw = 0.0);
	void PlayClip(FAgent& A, EWbClip Clip, bool bRestart = false);
	void Stride(FAgent& A, double Move, double Dt);   // the legs, for Move metres of ground
	void ReadTrains();
	bool TrainNear(const FVector2D& P, double Radius) const;
	static float Rand01(uint32& Rng);
	static double Range(uint32& Rng, double A, double B) { return A + (B - A) * double(Rand01(Rng)); }

	// ---- WbLifePeople.cpp ----
	void StepVillager(FAgent& A, int32 Index, double Dt);
	void StepWalker(FAgent& A, int32 Index, double Dt);
	void StepWorker(FAgent& A, double Dt);
	void StepIdler(FAgent& A, int32 Index, double Dt);
	int32 PickDoor(FAgent& A, bool bHomeOnly);
	void EndVisit(FAgent& A);

	// ---- WbLifeAnimals.cpp ----
	void BuildHerds();
	void StepHerds(double Dt);
	void StepHerdAnimal(FAgent& A, int32 Index, FHerd& Herd, double Dt);
	void BuildWaterfowl();
	void StepDuck(FAgent& A, int32 Index, double Dt);
	void StepHen(FAgent& A, double Dt);
	void BuildBirds();
	void StepBird(FAgent& A, int32 Index, double Dt);

	// ---- WbLifeStation.cpp ----
	void BuildStations();
	void StepStations(double Dt);
	void TopUpCrowds(double Dt);   // rail (building): a station's crowd follows the passengers the simulation has waiting there
	void StepPassenger(FAgent& A, int32 Index, double Dt);
	void StepPorter(FAgent& A, int32 Index, double Dt);
	void StepGuard(FAgent& A, int32 Index, double Dt);
	void BuildCarts();
	void StepCart(FAgent& A, int32 Index, double Dt);

	FWbLifeRender Render;
	FWbLifeWorld World;
	uint32 GroundRevision = 0;   // big maps and memory: the terrain's ground window this grid was built for
	TSharedPtr<FWbLifeWorld, ESPMode::ThreadSafe> NextWorld;   // the next grid, being built on a worker thread
	std::atomic<bool> bNextWorldDone { false };
	double NextWorldMs = 0.0;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	TArray<FAgent> Agents;
	TArray<FHerd> Herds;
	TArray<FStation> Stations;
	TArray<FTrainNow> Trains;
	TArray<int32> Villagers;                     // indices of everyone who can be called on
	struct FFlock { FVector2D Centre, Home; double Radius = 40.0, Height = 30.0; uint32 Rng = 1; double Scare = 0.0; FVector2D Tree; bool bPerched = false; double Left = 0.0; };
	TArray<FFlock> Flocks;
	struct FCart { int32 Body = -1, BodySlot = -1; TArray<int32> WheelKind, WheelSlot; TArray<FVector> WheelAt; TArray<double> WheelRadius; int32 Horse = -1, Carter = -1; FVector Hitch = FVector::ZeroVector, Seat = FVector::ZeroVector; bool bRider = false; double Rolled = 0.0; FVector2D Pos; double Yaw = 0.0, Z = 0.0; FVector2D Park; double ParkYaw = 0.0; int32 Stop = -1; };
	TArray<FCart> Carts;
	TArray<FVector3d> Still;                     // placed figures that cannot move: x, y, radius (they stand in the way)
	uint64 PlatformsSeen = 0;                    // rail (building): the station tiles the world was last built from, as a number
	TArray<FVector2D> CartStops;
	TArray<double> CartStopYaw;

	const AWbTerrain* Terrain = nullptr;
	FWbSimBridge* Bridge = nullptr;
	TUniquePtr<FWbRailSim> Rail;                 // a reader of the bridge's simulation: tiles, lines, trains
	bool bOff = false, bReview = false, bBegun = false, bStandIn = false;
	bool bTrainsKnown = false;                   // false while catching up after a cut: nobody boards a train nobody saw
	uint32 MapSeed = 1;

	double Clock = 0.0;          // game seconds
	int32 DressedYear = 0;       // the year everybody's clothes were last chosen for
	double WardrobeCheck = 0.0;  // real seconds until the year is next looked at
	int32 Undressed = 0;         // people still to change into this year's clothes
	int64 StepsDone = 0;
	// rail (the decades): on a large map a route costs about 2 ms to plan; a frame plans a few, near the camera only.
	int32 RoutesThisFrame = 0;
	FVector2D EyeXY = FVector2D::ZeroVector;
	bool bHaveEye = false;
	FStats Stats;
	double LogClock = 0.0, SumStep = 0.0, SumDraw = 0.0, SumPush = 0.0;
	int32 LogFrames = 0;
};
