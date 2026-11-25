// The trains as drawn: every frame each vehicle is posed where wb::present puts it on the rounded line, between two
// ticks (alpha), as instanced meshes (one per vehicle kind), with turning wheelsets and the engine's coupling rods.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbMotion.h"
#include "WbTrains.generated.h"

class UInstancedStaticMeshComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UWbGame;

/** One steam puff (drawing only). */
struct FWbPuff { FVector P = FVector::ZeroVector, V = FVector::ZeroVector; float Age = 0.0f, Life = 3.0f, Size = 40.0f; };

UCLASS()
class WAYBILL_API AWbTrains : public AActor
{
	GENERATED_BODY()

public:
	AWbTrains();
	void Init(UWbGame* InGame);
	void Draw(float Alpha);
	/** Where a train's engine is now (Unreal units), for the camera and scripts. False when there is no such train. */
	bool EnginePos(uint32 Id, FVector& Out) const;
	int32 NumVehicles() const { return Drawn; }
	/** n5-sharp: `train.trace <id>` writes a line a frame to <out>/trace.csv: the real clock, the frame's time, the tick
	 *  debt, the camera and every drawn vehicle of that train on the screen (pixels), to measure how smoothly it moves. */
	void TraceFrame(float Dt, float Alpha);

private:
	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	/** The instanced component of a mesh and livery (index mesh * 4 + livery), made when first needed. */
	UInstancedStaticMeshComponent* Comp(int32 Index);
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Kinds;
	TArray<FTransform> Xf[44 * 4];      // NumMeshes * MaxLiveries in WbTrains.cpp (step 4a: 44 with the wheelsets, load marks, the diesels, bogies, tank wagon, cement hopper; step 3: 33 with the clay load, the Lapwing and the Heron; WbTrains.cpp checks it) (hero-3: 14 with the wagon loads; 2a: 18 with the chain's wagon and loads)
	TMap<uint32, FVector> Engines;
	TSet<uint32> SteamEngines;     // step 4a: the trains drawn this frame whose engine has a chimney
	uint64 TurnSerialSeen = 0;     // step 3: the turn of an age whose whistles are blown ...
	TSet<uint32> TurnWhistled;     // ... and the engines that have
	int32 Drawn = 0;
	// fix-2a: motion vectors. Each instance's key (train id, vehicle, part) beside Xf, and each component's last frame
	TArray<TArray<uint64>> XfKeys;
	TArray<FWbMotion> Motion;
	FWbMotion DoorMotion[2], PuffMotion;
	void KeyParts(uint64 VehicleKey);

	// Steam (art helper): puffs from each engine's chimney rise, grow, drift and fade; drawn as instances of the art's
	// fx_steam_puff (M_TileSteam: alpha in custom data 0). Only for show: never touches the simulation.
	void Steam(float Dt, const TMap<uint32, FTransform>& Chimneys, const TMap<uint32, float>& Speeds);
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Puffs;
	TArray<FWbPuff> PuffList;
	TMap<uint32, float> EmitDebt;
	TMap<uint32, FVector> LastEngine;
	FRandomStream Rng{ 1900 };
	// The Niagara steam (/Game/Tiles/Fx/NS_Steam, built by wb.steamfx): one component per engine; puffs when it is missing.
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> SteamSystem;
	UPROPERTY(Transient) TMap<uint32, TObjectPtr<UNiagaraComponent>> SteamFx;

	// art-rail: depot doors that open for a train (WbTrains.cpp Doors)
	struct FWbDoor { float Open = 0.0f, Since = 1000.0f, Grow = 0.0f; bool Seen = false; };
	void Doors(float Dt);
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> DoorComp[2];
	TMap<uint32, FWbDoor> DoorState;
	TArray<FVector> DoorVeh;     // drawn vehicles this frame: map x, y and yaw (degrees)
	TArray<FVector> TraceP;      // n5-sharp: the traced train's vehicles this frame (world)
	FString TraceText;
	int32 TraceLines = 0;
	TArray<FVector> SteamBodies; // hero-3: drawn vehicles as pairs (middle at half height, half length along it), for steam.clear
};
