#include "WbTrainRender.h"
#include "WbAssets.h"
#include "WbWeather.h"

#include "Async/ParallelFor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "WbRailSim.h"

namespace
{
	FVector V3(const wb::present::Vec3& V) { return FVector(V.x, V.y, V.z); }
}

FName FWbTrainRender::AssetOfVehicle(const wb::VehicleType& Type)
{
	// The roster's ids and the art's ids differ for three vehicles (reported: the roster should carry `asset` lines).
	static const TMap<FName, FName> Alias = {
		{ TEXT("tender_express_a"), TEXT("tender_a") },
		{ TEXT("coach_bogie_a"), TEXT("coach_a") },
		{ TEXT("wagon_brake_a"), TEXT("wagon_van_a") },
	};
	const FName Asset(UTF8_TO_TCHAR(Type.asset.empty() ? Type.id.c_str() : Type.asset.c_str()));
	if (const FName* Found = Alias.Find(Asset)) { return *Found; }
	return Asset;
}

void FWbTrainRender::Init(AActor* InOwner, FWbRailSim* InSim)
{
	Owner = InOwner;
	Sim = InSim;
}

int32 FWbTrainRender::BatchOf(FName Mesh)
{
	if (const int32* Found = BatchIndex.Find(Mesh)) { return *Found; }
	FBatch Batch;
	Batch.Mesh = Mesh;
	const int32 Index = Batches.Add(MoveTemp(Batch));
	BatchIndex.Add(Mesh, Index);
	return Index;
}

void FWbTrainRender::BuildKinds(const wb::Content& Content)
{
	Kinds.SetNum(int32(Content.vehicles.size()));
	for (int32 i = 0; i < Kinds.Num(); ++i)
	{
		FKind& Kind = Kinds[i];
		Kind.Asset = AssetOfVehicle(Content.vehicles[size_t(i)]);
		Kind.Parts.Reset();
		Kind.BodyBatch = BatchOf(Kind.Asset);
		const FWbRailAssetDef& Def = WbRail::Asset(Kind.Asset);
		int32 Bogies = 0;
		double Driver = 0.0, AnyWheel = 0.0;
		for (const FWbRailPartDef& P : Def.Parts)
		{
			FPart Part;
			Part.Batch = BatchOf(P.Mesh);
			Part.Kind = P.Kind;
			Part.At = P.At;
			Part.Radius = P.Radius;
			Part.Crank = P.CrankRadius;
			Part.Phase = P.PhaseRad;
			Part.Rod = P.RodLength;
			if (P.Kind == EWbRailPart::Wheelset)
			{
				if (P.CrankRadius > 0.0 && Driver <= 0.0) { Driver = P.Radius; }
				if (AnyWheel <= 0.0) { AnyWheel = P.Radius; }
			}
			if (P.Kind == EWbRailPart::Bogie)
			{
				Part.bIsBogie = true;
				Part.Bogie = Bogies;
				Kind.Parts.Add(Part);
				for (const FWbRailPartDef& C : P.Children)
				{
					FPart Child;
					Child.Batch = BatchOf(C.Mesh);
					Child.Kind = C.Kind;
					Child.Bogie = Bogies;
					Child.At = C.At;
					Child.Radius = C.Radius;
					Kind.Parts.Add(Child);
				}
				++Bogies;
			}
			else
			{
				Kind.Parts.Add(Part);
			}
		}
		Kind.DriverRadius = Driver > 0.0 ? Driver : (AnyWheel > 0.0 ? AnyWheel : 0.5);
	}
	bKindsBuilt = true;
}

void FWbTrainRender::Rebuild(const wb::Snapshot& Snapshot)
{
	for (FBatch& Batch : Batches) { Batch.Count = 0; Batch.Custom.Reset(); }
	Layouts.SetNum(int32(Snapshot.trains.size()));
	Trains.SetNum(int32(Snapshot.trains.size()));
	int32 Vehicles = 0;
	for (int32 t = 0; t < Layouts.Num(); ++t)
	{
		const wb::present::TrainView& View = Snapshot.trains[size_t(t)];
		FLayout& Layout = Layouts[t];
		Layout.Slots.Reset();
		FWbTrainState& State = Trains[t];
		State = FWbTrainState();
		State.Id = View.id;
		State.FirstVehicle = Vehicles;
		for (const wb::u16 Type : View.vehicles)
		{
			if (!Kinds.IsValidIndex(Type)) { continue; }
			const FKind& Kind = Kinds[Type];
			if (State.NumVehicles == 0) { State.LocoAsset = Kind.Asset; State.DriverRadius = Kind.DriverRadius; }
			// How this vehicle has weathered: its kind's age (the express is the best kept, the goods wagons the
			// worst), varied per vehicle; body and parts share it, so a wheel is as dirty as its wagon. The hook
			// for the simulation: WbWeather::ForVehicle takes the distance run since cleaning and the years since
			// paint; write the result here again when they change.
			float Data[WbWeather::NumFloats];
			const FWbAssetInfo* Info = FWbAssets::Get().Find(Kind.Asset);
			const uint32 Key = View.id * 131u + uint32(State.NumVehicles) * 7919u + 17u;
			WbWeather::Fill(Data, 0.5f, 1.0f, Info ? WbWeather::ForVehicle(*Info, Key) : FWbWeatherInstance());
			auto Take = [&](int32 BatchIndex)
			{
				FBatch& B = Batches[BatchIndex];
				B.Custom.SetNumZeroed((B.Count + 1) * WbWeather::NumFloats);
				FMemory::Memcpy(&B.Custom[B.Count * WbWeather::NumFloats], Data, sizeof(Data));
				Layout.Slots.Add(B.Count++);
			};
			Take(Kind.BodyBatch);
			for (const FPart& Part : Kind.Parts) { Take(Part.Batch); }
			++State.NumVehicles;
			++Vehicles;
		}
	}
	Bodies.SetNum(Vehicles);
	Stats.Trains = Layouts.Num();
	Stats.Vehicles = Vehicles;
	Stats.Instances = 0;
	Stats.Components = 0;
	for (FBatch& Batch : Batches)
	{
		Batch.Transforms.SetNum(Batch.Count);
		for (FTransform& Xf : Batch.Transforms) { Xf = FTransform(FQuat::Identity, FVector(0, 0, -100000.0), FVector::OneVector); }
		if (Batch.Count > 0 && !Batch.Component.IsValid())
		{
			Batch.Component = WbRail::MakeInstances(Owner, Batch.Mesh, WbWeather::NumFloats, true);
			// Without the previous transform of every instance the temporal anti-aliasing smears whatever moves:
			// the rods and spokes came out as ghosts in the first captures.
			if (UInstancedStaticMeshComponent* New = Batch.Component.Get()) { New->SetHasPerInstancePrevTransforms(true); }
		}
		Batch.Previous.Reset();
		if (UInstancedStaticMeshComponent* C = Batch.Component.Get())
		{
			C->ClearInstances();
			if (Batch.Count > 0)
			{
				C->AddInstances(Batch.Transforms, false, true);
				for (int32 i = 0; i < Batch.Count && (i + 1) * WbWeather::NumFloats <= Batch.Custom.Num(); ++i)
				{
					C->SetCustomData(i, MakeArrayView(&Batch.Custom[i * WbWeather::NumFloats], WbWeather::NumFloats), i + 1 == Batch.Count);
				}
			}
			Stats.Instances += Batch.Count;
			++Stats.Components;
		}
	}
}

void FWbTrainRender::PoseOne(const wb::Snapshot& Snapshot, int32 TrainIndex, double Alpha)
{
	const wb::present::TrainView& View = Snapshot.trains[size_t(TrainIndex)];
	FWbTrainState& State = Trains[TrainIndex];
	const FLayout& Layout = Layouts[TrainIndex];
	int32 Slot = 0;
	int32 BodyIndex = State.FirstVehicle;
	// A vehicle that is not on the map (its train waits in a depot, or it has not come out of the depot yet) keeps
	// its instances, far below the land: nothing is added or removed while a train leaves its depot.
	static const FTransform Away(FQuat::Identity, FVector(0.0, 0.0, -1.0e7));
	const auto PutAway = [&](wb::u16 Type)
	{
		if (!Kinds.IsValidIndex(Type)) { return; }
		const FKind& Kind = Kinds[Type];
		if (Slot + 1 + Kind.Parts.Num() > Layout.Slots.Num()) { return; }
		Bodies[BodyIndex++] = FWbRailFrame::Facing(FVector(0.0, 0.0, -1.0e5), FVector(0.0, 1.0, 0.0), FVector::UpVector);
		Batches[Kind.BodyBatch].Transforms[Layout.Slots[Slot++]] = Away;
		for (const FPart& Part : Kind.Parts) { Batches[Part.Batch].Transforms[Layout.Slots[Slot++]] = Away; }
	};
	State.State = View.state;
	if (wb::TrainState(View.state) == wb::TrainState::InDepot || View.path.empty())
	{
		State.Speed = 0.0;
		for (const wb::u16 Type : View.vehicles) { PutAway(Type); }
		return;
	}
	wb::present::TrainPose Pose;
	Sim->PoseTrain(Snapshot.map->map, View, Alpha, Pose);
	State.Speed = Pose.speed_m_s;
	State.Rolled = Pose.rolled_m;
	for (const wb::present::VehiclePose& Vp : Pose.vehicles)
	{
		if (!Kinds.IsValidIndex(Vp.type)) { continue; }
		if (!Vp.visible) { PutAway(Vp.type); continue; }
		const FKind& Kind = Kinds[Vp.type];
		if (Slot + 1 + Kind.Parts.Num() > Layout.Slots.Num()) { break; }
		const FWbRailFrame Body = FWbRailFrame::Facing(V3(Vp.body.pos), V3(Vp.body.forward), V3(Vp.body.up));
		Bodies[BodyIndex++] = Body;
		Batches[Kind.BodyBatch].Transforms[Layout.Slots[Slot++]] = Body.ToUE();
		// One angle for everything on the driving axles, so rods and wheels can never drift apart.
		const double Drive = Pose.rolled_m / Kind.DriverRadius;
		FWbRailFrame BogieFrame = Body;
		for (const FPart& Part : Kind.Parts)
		{
			FWbRailFrame F = Body;
			if (Part.bIsBogie)
			{
				if (Part.Bogie < int32(Vp.bogies.size()))
				{
					const wb::present::Xform& B = Vp.bogies[size_t(Part.Bogie)];
					// The pivot stays where the body carries it; the truck turns to the track under it.
					BogieFrame = FWbRailFrame::Facing(Body.Point(Part.At), V3(B.forward), V3(B.up));
				}
				else
				{
					BogieFrame = Body.Child(Part.At);
				}
				F = BogieFrame;
			}
			else
			{
				const FWbRailFrame& Parent = Part.Bogie >= 0 ? BogieFrame : Body;
				switch (Part.Kind)
				{
				case EWbRailPart::Wheelset:
					F = Parent.Child(Part.At).AboutX(Pose.rolled_m / Part.Radius);
					break;
				case EWbRailPart::CouplingRod:
				{
					// Stays level; its pin end travels the crank circle. Origin: the pin when it is straight down.
					const double A = Drive + Part.Phase;
					F = Parent.Child(Part.At + FVector(0.0, Part.Crank * FMath::Sin(A), Part.Crank - Part.Crank * FMath::Cos(A)));
					break;
				}
				case EWbRailPart::Crosshead:
				case EWbRailPart::ConnectingRod:
				{
					// Exact slider-crank: the big end stays on the crank pin at every angle.
					const double A = Drive + Part.Phase;
					const double R = Part.Crank, L = FMath::Max(Part.Rod, R + 0.01);
					const double Lift = -R * FMath::Cos(A);
					const double Slide = R * FMath::Sin(A) + L - FMath::Sqrt(L * L - Lift * Lift);
					F = Parent.Child(Part.At + FVector(0.0, Slide, 0.0));
					if (Part.Kind == EWbRailPart::ConnectingRod) { F = F.AboutX(FMath::Asin(Lift / L)); }
					break;
				}
				default:
					F = Parent.Child(Part.At);
					break;
				}
			}
			Batches[Part.Batch].Transforms[Layout.Slots[Slot++]] = F.ToUE();
		}
	}
}

void FWbTrainRender::Update(const wb::Snapshot& Snapshot, double Alpha, double DeltaSeconds)
{
	if (!Owner || !Sim || !Snapshot.map) { return; }
	if (!bKindsBuilt) { BuildKinds(Sim->Content()); }
	// The instance layout only changes when trains or consists do.
	uint64 Sig = Snapshot.trains.size();
	for (const wb::present::TrainView& View : Snapshot.trains)
	{
		Sig = Sig * 1099511628211ull + View.id;
		for (const wb::u16 Type : View.vehicles) { Sig = Sig * 1099511628211ull + Type; }
	}
	bool bRebuilt = false;
	if (Sig != Signature)
	{
		Signature = Sig;
		Rebuild(Snapshot);
		bRebuilt = true;
	}
	const double T0 = FPlatformTime::Seconds();
	// Every slot is written afresh each frame, so last frame's array simply becomes the previous one.
	for (FBatch& Batch : Batches)
	{
		if (Batch.Previous.Num() == Batch.Transforms.Num()) { Swap(Batch.Previous, Batch.Transforms); }
		else { Batch.Previous = Batch.Transforms; }
	}
	const bool bFirst = bRebuilt;   // nothing has a previous place on the frame it appears
	ParallelFor(Layouts.Num(), [&](int32 TrainIndex) { PoseOne(Snapshot, TrainIndex, Alpha); });
	for (FWbTrainState& State : Trains)
	{
		double& Last = LastSpeed.FindOrAdd(State.Id, State.Speed);
		// The simulation's speed changes once a tick, so its raw derivative is a row of spikes: smooth it.
		double& Smooth = SmoothAccel.FindOrAdd(State.Id, 0.0);
		if (DeltaSeconds > 1e-5)
		{
			const double Raw = FMath::Clamp((State.Speed - Last) / DeltaSeconds, -3.0, 3.0);
			Smooth += (Raw - Smooth) * (1.0 - FMath::Exp(-DeltaSeconds * 2.5));
		}
		State.Accel = Smooth;
		Last = State.Speed;
	}
	const double T1 = FPlatformTime::Seconds();
	for (FBatch& Batch : Batches)
	{
		if (UInstancedStaticMeshComponent* C = Batch.Component.Get(); C && Batch.Count > 0)
		{
			const bool bHavePrevious = !bFirst && Batch.Previous.Num() == Batch.Transforms.Num();
			C->BatchUpdateInstancesTransforms(0, Batch.Transforms, bHavePrevious ? Batch.Previous : Batch.Transforms, true, true, false);
		}
	}
	const double T2 = FPlatformTime::Seconds();
	Stats.PoseMs = (T1 - T0) * 1000.0;
	Stats.PushMs = (T2 - T1) * 1000.0;
}

const FWbTrainState* FWbTrainRender::FindTrain(uint32 Id) const
{
	for (const FWbTrainState& State : Trains) { if (State.Id == Id) { return &State; } }
	return nullptr;
}
